#pragma once

#include <fmt/format.h>
#include <mutex>
#include <nacar/base/log/level.hxx>
#include <nacar/base/log/log-config.hxx>
#include <nacar/base/time/clock.hxx>
#include <nacar/base/time/instant.hxx>
#include <string>
#include <string_view>
#include <utility>

namespace nacar::log
{
struct Record
{
  Level level;
  Instant at;
  std::string message;
};

class Sink
{
public:
  virtual ~Sink() = default;
  virtual void write(const Record& record) = 0;
};

class StderrSink final : public Sink
{
public:
  void write(const Record& record) override;

private:
  std::mutex mutex_;
};

namespace detail
{
void platformEmit(Level level, std::string_view text);
}

class PlatformSink final : public Sink
{
public:
  using Emit = void (*)(Level level, std::string_view text);

  explicit PlatformSink(Emit emit = detail::platformEmit);
  void write(const Record& record) override;

private:
  Emit emit_;
  std::mutex mutex_;
};

struct LogConfig
{
  Sink& sink;
  const Clock& clock;
  Level level;
};

void configure(const LogConfig& config);
std::string_view levelName(Level level);
std::string formatRecord(const Record& record);

namespace detail
{
bool enabled(Level level);
void emit(Level level, std::string message);

template <Level level, typename... Args>
void logAt(fmt::format_string<Args...> format, Args&&... args)
{
  if constexpr (level >= MIN_LEVEL) {
    if (enabled(level)) {
      emit(level, fmt::format(format, std::forward<Args>(args)...));
    }
  }
}
}

template <typename... Args>
void trace(fmt::format_string<Args...> format, Args&&... args)
{
  detail::logAt<Level::trace>(format, std::forward<Args>(args)...);
}

template <typename... Args>
void debug(fmt::format_string<Args...> format, Args&&... args)
{
  detail::logAt<Level::debug>(format, std::forward<Args>(args)...);
}

template <typename... Args>
void info(fmt::format_string<Args...> format, Args&&... args)
{
  detail::logAt<Level::info>(format, std::forward<Args>(args)...);
}

template <typename... Args>
void warn(fmt::format_string<Args...> format, Args&&... args)
{
  detail::logAt<Level::warn>(format, std::forward<Args>(args)...);
}

template <typename... Args>
void error(fmt::format_string<Args...> format, Args&&... args)
{
  detail::logAt<Level::error>(format, std::forward<Args>(args)...);
}
}
