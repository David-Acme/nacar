#include "measure/measure-run.hxx"

#include "measure/measure-counters.hxx"
#include "measure/measure-errors.hxx"
#include "measure/measure-platform.hxx"
#include "measure/measure-protocol.hxx"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fmt/format.h>
#include <mutex>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <ratio>
#include <string>
#include <thread>
#include <tl/expected.hpp>
#include <utility>

namespace nacar::measure
{
namespace
{
using Clock = std::chrono::steady_clock;
constexpr auto READ_CHUNK = std::size_t{4096};
constexpr auto LINE_END = '\n';
constexpr auto SETTLE = std::chrono::milliseconds{100};

enum class EventKind : std::uint8_t
{
  record,
  end,
  failure,
};

struct ReportEvent
{
  EventKind kind = EventKind::end;
  ReportRecord record;
  Error error;
  Clock::time_point at;
};

class ReportChannel
{
public:
  explicit ReportChannel(ChildHandles child) : child_{child} {}

  void start()
  {
    reader_ = std::thread{[this] { readLoop(); }};
  }

  void join()
  {
    if (reader_.joinable()) {
      reader_.join();
    }
  }

  std::optional<ReportEvent> next(Clock::time_point deadline)
  {
    auto lock = std::unique_lock{mutex_};
    ready_.wait_until(lock, deadline, [this] { return !events_.empty(); });
    if (events_.empty()) {
      return std::nullopt;
    }
    auto event = std::move(events_.front());
    events_.pop_front();
    return event;
  }

private:
  void push(ReportEvent event)
  {
    {
      const auto lock = std::scoped_lock{mutex_};
      events_.push_back(std::move(event));
    }
    ready_.notify_all();
  }

  void readLoop()
  {
    auto buffer = std::array<char, READ_CHUNK>{};
    auto pending = std::string{};
    while (true) {
      const auto count = readReport(child_, buffer.data(), buffer.size());
      const auto at = Clock::now();
      if (!count) {
        push(ReportEvent{.kind = EventKind::failure,
                         .record = {},
                         .error = count.error(),
                         .at = at});
        return;
      }
      if (*count == 0) {
        if (pending.empty()) {
          push(ReportEvent{.kind = EventKind::end,
                           .record = {},
                           .error = {},
                           .at = at});
        }
        else {
          push(ReportEvent{.kind = EventKind::failure,
                           .record = {},
                           .error =
                               fail(measure_errors::RECORD_MALFORMED, pending)
                                   .value(),
                           .at = at});
        }
        return;
      }
      pending.append(buffer.data(), *count);
      for (auto newline = pending.find(LINE_END); newline != std::string::npos;
           newline = pending.find(LINE_END)) {
        const auto line = pending.substr(0, newline);
        pending.erase(0, newline + 1U);
        const auto record = parseReportRecord(line);
        if (!record) {
          push(ReportEvent{.kind = EventKind::failure,
                           .record = {},
                           .error = record.error(),
                           .at = at});
          return;
        }
        push(ReportEvent{.kind = EventKind::record,
                         .record = *record,
                         .error = {},
                         .at = at});
      }
    }
  }

  ChildHandles child_;
  std::mutex mutex_;
  std::condition_variable ready_;
  std::deque<ReportEvent> events_;
  std::thread reader_;
};

struct Observation
{
  double coldStartMs = 0.0;
  std::uint64_t idleFrames = 0;
  std::optional<std::uint64_t> idleWakeups;
  std::optional<std::uint64_t> livePeakRss;
  std::chrono::milliseconds idleElapsed{0};
};

tl::unexpected<Error> idleError(const ReportEvent& event)
{
  if (event.kind == EventKind::failure) {
    return tl::unexpected<Error>{event.error};
  }
  if (event.kind == EventKind::end) {
    return fail(measure_errors::CHILD_EXITED_EARLY);
  }
  return fail(measure_errors::RECORD_ORDER, "a record during the idle window");
}

Result<Observation> observe(const MeasureRequest& request,
                            const ChildHandles& child, ReportChannel& channel,
                            Clock::time_point start)
{
  const auto first = channel.next(start + request.timeout);
  if (!first) {
    return fail(measure_errors::FIRST_FRAME_TIMEOUT,
                "no first-frame record within " +
                    std::to_string(request.timeout.count()) + " s");
  }
  if (first->kind == EventKind::failure) {
    return tl::unexpected<Error>{first->error};
  }
  if (first->kind == EventKind::end) {
    return fail(measure_errors::FIRST_FRAME_MISSING);
  }
  if (first->record.kind != RecordKind::firstFrame) {
    return fail(measure_errors::RECORD_ORDER, "frames before first-frame");
  }

  const auto windowStart = first->at + SETTLE;
  if (const auto settling = channel.next(windowStart); settling) {
    return idleError(*settling);
  }
  auto before = std::optional<WakeupSample>{};
  const auto sampleStart = Clock::now();
  if (wakeupsSupported()) {
    auto sample = wakeupSample(child);
    if (!sample) {
      return tl::unexpected<Error>{sample.error()};
    }
    before = *sample;
  }

  if (const auto idle = channel.next(sampleStart + request.idleWindow); idle) {
    return idleError(*idle);
  }
  const auto sampleEnd = Clock::now();

  auto observation = Observation{};
  observation.coldStartMs =
      std::chrono::duration<double, std::milli>(first->at - start).count();
  observation.idleElapsed =
      std::chrono::duration_cast<std::chrono::milliseconds>(sampleEnd -
                                                            sampleStart);
  if (before) {
    auto after = wakeupSample(child);
    if (!after) {
      return tl::unexpected<Error>{after.error()};
    }
    auto delta = wakeupDelta(*before, *after);
    if (!delta) {
      return tl::unexpected<Error>{delta.error()};
    }
    observation.idleWakeups =
        wakeupsExact() ? *delta : std::min(*delta, std::uint64_t{1U});
  }

  auto livePeak = livePeakRssBytes(child);
  if (!livePeak) {
    return tl::unexpected<Error>{livePeak.error()};
  }
  observation.livePeakRss = *livePeak;
  if (const auto quit = requestQuit(child); !quit) {
    return tl::unexpected<Error>{quit.error()};
  }
  const auto quitDeadline = Clock::now() + request.timeout;
  auto framesAtExit = std::optional<std::uint64_t>{};
  auto ended = false;
  while (!ended) {
    const auto event = channel.next(quitDeadline);
    if (!event) {
      return fail(measure_errors::QUIT_TIMEOUT);
    }
    if (event->kind == EventKind::failure) {
      return tl::unexpected<Error>{event->error};
    }
    if (event->kind == EventKind::end) {
      ended = true;
    }
    else if (event->record.kind != RecordKind::frames || framesAtExit) {
      return fail(measure_errors::RECORD_ORDER,
                  "a second or unexpected record at exit");
    }
    else {
      framesAtExit = event->record.count;
    }
  }
  if (!framesAtExit) {
    return fail(measure_errors::FRAMES_MISSING);
  }
  if (*framesAtExit < first->record.count) {
    return fail(measure_errors::FRAMES_DECREASED,
                std::to_string(*framesAtExit) + " < " +
                    std::to_string(first->record.count));
  }
  observation.idleFrames = *framesAtExit - first->record.count;
  return observation;
}
}

Result<Measurement> runMeasurement(const MeasureRequest& request)
{
  const auto start = Clock::now();
  auto spawned = startChild(
      ChildRequest{.program = request.program, .arguments = request.arguments});
  if (!spawned) {
    return tl::unexpected<Error>{spawned.error()};
  }
  const auto child = *spawned;
  auto channel = ReportChannel{child};
  channel.start();
  auto observed = observe(request, child, channel, start);
  if (!observed) {
    static_cast<void>(forceStop(child));
  }
  channel.join();
  auto exited = waitForExit(child);
  static_cast<void>(closeChild(child));
  if (!observed && exited && !exited->exitedNormally &&
      nacar::is(observed.error(), measure_errors::FRAMES_MISSING)) {
    return fail(measure_errors::CHILD_EXITED_EARLY,
                "killed by signal " + std::to_string(exited->code) +
                    " before its frames record");
  }
  if (!observed) {
    return tl::unexpected<Error>{observed.error()};
  }
  if (!exited) {
    return tl::unexpected<Error>{exited.error()};
  }
  if (!exited->exitedNormally || exited->code != 0) {
    return fail(measure_errors::CHILD_FAILED,
                "exited normally: " +
                    std::string{exited->exitedNormally ? "yes" : "no"} +
                    ", code or signal: " + std::to_string(exited->code));
  }
  const auto peak =
      observed->livePeakRss ? observed->livePeakRss : exited->peakRssBytes;
  if (!peak) {
    return fail(measure_errors::COUNTER_FAILED,
                "no peak resident size was read");
  }
  auto measurement = Measurement{};
  measurement.coldStartMs = observed->coldStartMs;
  measurement.peakRssBytes = *peak;
  measurement.idleWakeups = observed->idleWakeups;
  measurement.idleFrames = observed->idleFrames;
  measurement.idleElapsed = observed->idleElapsed;
  return measurement;
}

std::string formatMetrics(const Measurement& measurement)
{
  auto text = fmt::format("cold-start-ms {} ms\n", measurement.coldStartMs);
  text += fmt::format("peak-rss {} bytes\n", measurement.peakRssBytes);
  if (measurement.idleWakeups) {
    text += fmt::format("idle-wakeups {} count\n", *measurement.idleWakeups);
  }
  text += fmt::format("idle-frames {} count\n", measurement.idleFrames);
  return text;
}
}
