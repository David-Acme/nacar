#include <android/log.h>
#include <nacar/base/log/level.hxx>
#include <nacar/base/log/log.hxx>
#include <string>
#include <string_view>

namespace nacar::log::detail
{
namespace
{
constexpr const char* TAG = "nacar";

android_LogPriority priority(Level level)
{
  switch (level) {
    case Level::trace:
      return ANDROID_LOG_VERBOSE;
    case Level::debug:
      return ANDROID_LOG_DEBUG;
    case Level::info:
      return ANDROID_LOG_INFO;
    case Level::warn:
      return ANDROID_LOG_WARN;
    case Level::error:
      return ANDROID_LOG_ERROR;
  }
  return ANDROID_LOG_UNKNOWN;
}
}

void platformEmit(Level level, std::string_view text)
{
  const auto message = std::string{text.substr(0, text.size() - 1)};
  static_cast<void>(__android_log_write(priority(level), TAG, message.c_str()));
}
}
