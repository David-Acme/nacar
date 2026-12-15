#include "base/time/environment.hxx"

#include <cstdlib>
#include <optional>
#include <string>

namespace nacar::tz_detail
{
std::optional<std::string> environmentValue(const char* name)
{
  const auto* value = std::getenv(name);
  if (value == nullptr) {
    return std::nullopt;
  }
  return std::string{value};
}
}
