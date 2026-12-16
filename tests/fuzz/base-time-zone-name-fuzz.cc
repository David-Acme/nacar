#include "base/time/posix-tz.hxx"
#include "base/time/tz-source.hxx"
#include "base/time/tzdata/windows-zones.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>

namespace
{
constexpr std::size_t MAX_ZONE_NAME_SIZE = 39;
constexpr std::size_t MAX_COMPONENT_SIZE = 14;
constexpr char ZONE_SEPARATOR = '/';
constexpr std::string_view UTC_ZONE_NAME = "UTC";

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

bool isAllowedByte(char value)
{
  return (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
         (value >= '0' && value <= '9') || value == '.' || value == '-' ||
         value == '_' || value == '+' || value == ZONE_SEPARATOR;
}

void requireAcceptedName(std::string_view name)
{
  require(!name.empty());
  require(name.size() <= MAX_ZONE_NAME_SIZE);
  require(name.find('\0') == std::string_view::npos);
  require(name.find('\\') == std::string_view::npos);
  require(name.find(':') == std::string_view::npos);
  require(name.front() != ZONE_SEPARATOR && name.front() != '-');
  require(std::ranges::all_of(name, isAllowedByte));
  auto remaining = name;
  while (true) {
    const auto slash = remaining.find(ZONE_SEPARATOR);
    const auto component = remaining.substr(0, slash);
    require(!component.empty());
    require(component.size() <= MAX_COMPONENT_SIZE);
    require(component.front() != '-');
    require(component != "." && component != "..");
    if (slash == std::string_view::npos) {
      return;
    }
    remaining.remove_prefix(slash + 1);
  }
}

void requireZoneNameFromTz(std::string_view tz)
{
  const auto zone = nacar::tz_detail::zoneNameFromTz(tz);
  if (tz.empty()) {
    require(zone.has_value() && *zone == UTC_ZONE_NAME);
    return;
  }
  auto value = tz;
  if (value.front() == ':') {
    value.remove_prefix(1);
  }
  if (!zone) {
    require(
        nacar::is(zone.error(), nacar::time_errors::INVALID_TIME_ZONE_NAME));
    require(!nacar::tz_detail::isValidZoneName(value));
    return;
  }
  if (value.starts_with(ZONE_SEPARATOR)) {
    require(nacar::tz_detail::isValidZoneName(*zone) || *zone == value);
    return;
  }
  require(*zone == value);
  if (nacar::tz_detail::isValidZoneName(value)) {
    requireAcceptedName(value);
  }
  else {
    require(nacar::tz_detail::parsePosixTz(value).has_value());
  }
}

void requireWindowsKey(std::string_view key)
{
  const auto iana = nacar::tz_detail::ianaZoneForWindowsKey(key);
  if (!iana) {
    require(
        std::ranges::none_of(nacar::tz_detail::WINDOWS_ZONES,
                             [key](const nacar::tz_detail::WindowsZone& zone) {
                               return zone.windowsName == key;
                             }));
    return;
  }
  require(nacar::tz_detail::isValidZoneName(*iana));
  require(std::ranges::any_of(nacar::tz_detail::WINDOWS_ZONES,
                              [key, iana](
                                  const nacar::tz_detail::WindowsZone& zone) {
                                return zone.windowsName == key &&
                                       zone.ianaName == *iana;
                              }));
}

void checkZoneNames(std::string_view name)
{
  const auto valid = nacar::tz_detail::isValidZoneName(name);
  if (valid) {
    requireAcceptedName(name);
  }
  const auto validated = nacar::tz_detail::validatedZoneName(name);
  require(validated.has_value() == valid);
  if (valid) {
    require(*validated == name);
  }
  else {
    require(nacar::is(validated.error(),
                      nacar::time_errors::INVALID_TIME_ZONE_NAME));
  }
  requireZoneNameFromTz(name);
  requireWindowsKey(name);
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::string(data, data + size);
  checkZoneNames(bytes);
  return 0;
}
