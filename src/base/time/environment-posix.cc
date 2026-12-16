#include "base/time/environment.hxx"

#include <cstdlib>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>

namespace nacar::tz_detail
{
Result<std::optional<std::string>> environmentText(const char* name)
{
  const auto* value = std::getenv(name);
  if (value == nullptr) {
    return std::nullopt;
  }
  return std::string{value};
}
}
