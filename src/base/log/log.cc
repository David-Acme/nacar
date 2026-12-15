#include <atomic>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <mutex>
#include <nacar/base/log/level.hxx>
#include <nacar/base/log/log.hxx>
#include <nacar/base/time/clock.hxx>
#include <nacar/base/time/instant.hxx>
#include <string>
#include <string_view>
#include <utility>

namespace nacar::log
{
namespace
{
constexpr std::string_view HEX_DIGITS = "0123456789abcdef";
constexpr std::size_t FIRST_PRINTABLE = 0x20;
constexpr std::size_t DELETE_CHARACTER = 0x7f;
constexpr std::size_t NIBBLE_BITS = 4;
constexpr std::size_t LOW_NIBBLE_MASK = 0x0f;

struct State
{
  std::mutex mutex;
  std::reference_wrapper<Sink> sink;
  std::reference_wrapper<const Clock> clock;
  std::atomic<Level> level;
};

PlatformSink& defaultSink()
{
  static PlatformSink sink;
  return sink;
}

const SystemClock& defaultClock()
{
  static const SystemClock clock{};
  return clock;
}

State& state()
{
  static State current{.mutex = {},
                       .sink = defaultSink(),
                       .clock = defaultClock(),
                       .level = Level::info};
  return current;
}

void appendEscaped(std::string& out, std::string_view text)
{
  for (const auto character : text) {
    const auto byte =
        static_cast<std::size_t>(static_cast<unsigned char>(character));
    if (character == '\\') {
      out += "\\\\";
    }
    else if (byte < FIRST_PRINTABLE || byte == DELETE_CHARACTER) {
      out += "\\x";
      out += HEX_DIGITS[byte >> NIBBLE_BITS];
      out += HEX_DIGITS[byte & LOW_NIBBLE_MASK];
    }
    else {
      out += character;
    }
  }
}

std::string timestamp(Instant at)
{
  auto text = formatInstant(at);
  if (text) {
    return std::move(*text);
  }
  return "@" + std::to_string(epochMs(at));
}
}

void StderrSink::write(const Record& record)
{
  const auto line = formatRecord(record);
  const std::scoped_lock lock{mutex_};
  static_cast<void>(std::fwrite(line.data(), 1, line.size(), stderr));
}

PlatformSink::PlatformSink(Emit emit) : emit_{emit} {}

void PlatformSink::write(const Record& record)
{
  const auto text = formatRecord(record);
  const std::scoped_lock lock{mutex_};
  emit_(record.level, text);
}

void configure(const LogConfig& config)
{
  auto& current = state();
  const std::scoped_lock lock{current.mutex};
  current.sink = std::ref(config.sink);
  current.clock = std::cref(config.clock);
  current.level.store(config.level, std::memory_order_relaxed);
}

std::string_view levelName(Level level)
{
  switch (level) {
    case Level::trace:
      return "trace";
    case Level::debug:
      return "debug";
    case Level::info:
      return "info";
    case Level::warn:
      return "warn";
    case Level::error:
      return "error";
  }
  return "unknown";
}

std::string formatRecord(const Record& record)
{
  auto line = timestamp(record.at);
  line += ' ';
  line += levelName(record.level);
  line += ' ';
  appendEscaped(line, record.message);
  line += '\n';
  return line;
}

namespace detail
{
bool enabled(Level level)
{
  return level >= state().level.load(std::memory_order_relaxed);
}

void emit(Level level, std::string message)
{
  auto& current = state();
  const std::scoped_lock lock{current.mutex};
  if (level < current.level.load(std::memory_order_relaxed)) {
    return;
  }
  current.sink.get().write(Record{.level = level,
                                  .at = current.clock.get().now(),
                                  .message = std::move(message)});
}
}
}
