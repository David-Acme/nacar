#include <nacar/base/log/level.hxx>
#include <nacar/base/log/log.hxx>
#include <os/log.h>
#include <string>
#include <string_view>

namespace nacar::log::detail
{
namespace
{
os_log_type_t osLogType(Level level)
{
  switch (level) {
    case Level::trace:
    case Level::debug:
      return OS_LOG_TYPE_DEBUG;
    case Level::info:
      return OS_LOG_TYPE_INFO;
    case Level::warn:
      return OS_LOG_TYPE_DEFAULT;
    case Level::error:
      return OS_LOG_TYPE_ERROR;
  }
  return OS_LOG_TYPE_DEFAULT;
}
}

void platformEmit(Level level, std::string_view text)
{
  const auto message = std::string{text.substr(0, text.size() - 1)};
  os_log_with_type(OS_LOG_DEFAULT, osLogType(level), "%{public}s",
                   message.c_str());
}
}
