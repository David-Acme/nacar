#include "measure/measure-errors.hxx"
#include "measure/measure-platform.hxx"
#include "measure/measure-run.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::measure::formatMetrics;
using nacar::measure::Measurement;
using nacar::measure::MeasureRequest;
using nacar::measure::runMeasurement;
using namespace std::chrono_literals;

constexpr auto PROBE = std::string_view{NACAR_MEASURE_PROBE_PATH};
constexpr auto ALLOCATION_BYTES = std::int64_t{256} * 1024 * 1024;
constexpr auto COLD_START_TOLERANCE_MS = NACAR_MEASURE_COLD_START_TOLERANCE_MS;
constexpr auto RSS_NOISE_BYTES = std::int64_t{2500000};
constexpr auto WAKE_PERIOD = std::chrono::milliseconds{100};
constexpr auto WAKE_TOLERANCE = std::uint64_t{1U};
constexpr auto WAKE_EXCESS_MAX = std::uint64_t{2U};
constexpr auto WAKE_PRESENCE = std::uint64_t{1U};
constexpr auto FRAME_EXCESS_MAX = std::uint64_t{2U};
constexpr auto SHORT_TIMEOUT = std::chrono::seconds{1};
constexpr auto DEFAULT_TIMEOUT = std::chrono::seconds{10};
constexpr auto SHORT_IDLE = std::chrono::seconds{1};
constexpr auto LONG_IDLE = std::chrono::seconds{2};
constexpr auto DELAY_MS = 300U;
constexpr auto SIGNAL_EXITS_REPORTED = NACAR_MEASURE_SIGNAL_EXITS != 0;

nacar::Result<Measurement> measureProbe(std::chrono::seconds idle,
                                        std::chrono::seconds timeout,
                                        std::vector<std::string> arguments)
{
  auto request = MeasureRequest{};
  request.program = std::string{PROBE};
  request.arguments = std::move(arguments);
  request.idleWindow = idle;
  request.timeout = timeout;
  return runMeasurement(request);
}

void requireMeasured(const nacar::Result<Measurement>& measured)
{
  const auto diagnosis = measured.has_value()
                             ? std::string{}
                             : std::string{measured.error().definition->code} +
                                   ": " + measured.error().detail;
  INFO(diagnosis);
  REQUIRE(measured.has_value());
}

bool wakeupsMeasured(const Measurement& measured)
{
  if (nacar::measure::wakeupsSupported()) {
    return true;
  }
  CHECK(!measured.idleWakeups.has_value());
  return false;
}
}

TEST_CASE("The cold start of a program that waits 300 ms is the wait plus the "
          "spawn overhead")
{
  const auto measured = measureProbe(SHORT_IDLE, DEFAULT_TIMEOUT,
                                     {"--delay-ms", std::to_string(DELAY_MS)});
  requireMeasured(measured);
  CHECK(measured->coldStartMs >= static_cast<double>(DELAY_MS));
  CHECK(measured->coldStartMs <=
        static_cast<double>(DELAY_MS) + COLD_START_TOLERANCE_MS);
}

TEST_CASE("Peak RSS grows by the 256 MiB that the program touches")
{
  const auto baseline = measureProbe(SHORT_IDLE, DEFAULT_TIMEOUT, {});
  requireMeasured(baseline);
  const auto measured =
      measureProbe(SHORT_IDLE, DEFAULT_TIMEOUT,
                   {"--allocate-bytes", std::to_string(ALLOCATION_BYTES)});
  requireMeasured(measured);
  const auto growth = static_cast<std::int64_t>(measured->peakRssBytes) -
                      static_cast<std::int64_t>(baseline->peakRssBytes);
  CHECK(growth >= ALLOCATION_BYTES - RSS_NOISE_BYTES);
  CHECK(growth <= ALLOCATION_BYTES + RSS_NOISE_BYTES);
}

TEST_CASE(
    "A program that never wakes has no idle wakeups and no idle frames in 2 s")
{
  const auto measured = measureProbe(LONG_IDLE, DEFAULT_TIMEOUT, {});
  requireMeasured(measured);
  if (wakeupsMeasured(*measured)) {
    const auto idle = measured->idleWakeups;
    if (!idle) {
      FAIL("idle wakeups were not measured");
      return;
    }
    CHECK(*idle == 0U);
  }
  CHECK(measured->idleFrames == 0U);
  CHECK(measured->idleElapsed >= std::chrono::milliseconds{2000});
}

TEST_CASE("A program that wakes every 100 ms has non-zero idle wakeups in 2 s")
{
  const auto measured =
      measureProbe(LONG_IDLE, DEFAULT_TIMEOUT,
                   {"--wake-every-ms", std::to_string(WAKE_PERIOD.count())});
  requireMeasured(measured);
  if (wakeupsMeasured(*measured)) {
    const auto idle = measured->idleWakeups;
    if (!idle) {
      FAIL("idle wakeups were not measured");
      return;
    }
    CHECK(*idle > 0U);
    const auto expected =
        nacar::measure::wakeupsExact()
            ? static_cast<std::uint64_t>(measured->idleElapsed.count() /
                                         WAKE_PERIOD.count())
            : WAKE_PRESENCE;
    CHECK(*idle + WAKE_TOLERANCE >= expected);
    CHECK(*idle <= expected + WAKE_EXCESS_MAX);
  }
}

TEST_CASE("Idle frames count the frames presented after the first frame")
{
  const auto measured =
      measureProbe(LONG_IDLE, DEFAULT_TIMEOUT,
                   {"--wake-every-ms", std::to_string(WAKE_PERIOD.count())});
  requireMeasured(measured);
  const auto expected = static_cast<std::uint64_t>(
      measured->idleElapsed.count() / WAKE_PERIOD.count());
  CHECK(measured->idleFrames + WAKE_TOLERANCE >= expected);
  CHECK(measured->idleFrames <= expected + FRAME_EXCESS_MAX);
}

TEST_CASE("A program that never reports its first frame times out")
{
  const auto measured =
      measureProbe(SHORT_IDLE, SHORT_TIMEOUT, {"--never-first-frame"});
  REQUIRE_FALSE(measured.has_value());
  CHECK(
      nacar::is(measured.error(), nacar::measure_errors::FIRST_FRAME_TIMEOUT));
}

TEST_CASE("A program that exits before its first frame is a missing "
          "first-frame record")
{
  const auto measured =
      measureProbe(SHORT_IDLE, DEFAULT_TIMEOUT, {"--exit-before-first-frame"});
  REQUIRE_FALSE(measured.has_value());
  CHECK(
      nacar::is(measured.error(), nacar::measure_errors::FIRST_FRAME_MISSING));
}

TEST_CASE("A program that crashes in the idle window fails the measurement")
{
  const auto measured =
      measureProbe(SHORT_IDLE, DEFAULT_TIMEOUT, {"--abort-after-first-frame"});
  REQUIRE_FALSE(measured.has_value());
  CHECK(nacar::is(measured.error(), nacar::measure_errors::CHILD_EXITED_EARLY));
}

TEST_CASE("A program without its frames record at exit fails the measurement")
{
  const auto measured =
      measureProbe(SHORT_IDLE, DEFAULT_TIMEOUT, {"--skip-frames-record"});
  REQUIRE_FALSE(measured.has_value());
  CHECK(nacar::is(measured.error(), nacar::measure_errors::FRAMES_MISSING));
}

TEST_CASE("A program that aborts after the quit request fails the measurement")
{
  const auto measured =
      measureProbe(SHORT_IDLE, DEFAULT_TIMEOUT, {"--abort-on-quit"});
  REQUIRE_FALSE(measured.has_value());
  if (SIGNAL_EXITS_REPORTED) {
    CHECK(
        nacar::is(measured.error(), nacar::measure_errors::CHILD_EXITED_EARLY));
  }
  else {
    CHECK(nacar::is(measured.error(), nacar::measure_errors::FRAMES_MISSING));
  }
}

TEST_CASE(
    "A program that writes a record outside the protocol fails the measurement")
{
  const auto measured =
      measureProbe(SHORT_IDLE, DEFAULT_TIMEOUT, {"--malformed-record"});
  REQUIRE_FALSE(measured.has_value());
  CHECK(nacar::is(measured.error(), nacar::measure_errors::RECORD_MALFORMED));
}

TEST_CASE("A program that exits with an error status fails the measurement")
{
  const auto measured =
      measureProbe(SHORT_IDLE, DEFAULT_TIMEOUT, {"--exit-status", "3"});
  REQUIRE_FALSE(measured.has_value());
  CHECK(nacar::is(measured.error(), nacar::measure_errors::CHILD_FAILED));
}

TEST_CASE(
    "A program that ignores the quit request is stopped after the timeout")
{
  const auto measured =
      measureProbe(SHORT_IDLE, SHORT_TIMEOUT, {"--ignore-quit"});
  REQUIRE_FALSE(measured.has_value());
  CHECK(nacar::is(measured.error(), nacar::measure_errors::QUIT_TIMEOUT));
}

TEST_CASE("A program that cannot be started is a spawn failure")
{
  auto request = MeasureRequest{};
  request.program = "nacar-no-such-program-for-measure";
  request.idleWindow = SHORT_IDLE;
  request.timeout = DEFAULT_TIMEOUT;
  const auto measured = runMeasurement(request);
  REQUIRE_FALSE(measured.has_value());
  CHECK(nacar::is(measured.error(), nacar::measure_errors::SPAWN_FAILED));
}

TEST_CASE("The metric lines use the perf gate format name, value and unit")
{
  auto measurement = Measurement{};
  measurement.coldStartMs = 12.5;
  measurement.peakRssBytes = 4000000U;
  measurement.idleWakeups = 0U;
  measurement.idleFrames = 3U;
  CHECK(formatMetrics(measurement) ==
        "cold-start-ms 12.5 ms\npeak-rss 4000000 bytes\nidle-wakeups 0 count\n"
        "idle-frames 3 count\n");
  measurement.idleWakeups.reset();
  CHECK(formatMetrics(measurement) ==
        "cold-start-ms 12.5 ms\npeak-rss 4000000 bytes\nidle-frames 3 count\n");
}
