#include "base/time/tz-source-windows.hxx"

#include "base/time/environment.hxx"
#include "base/time/tz-source.hxx"

#include <windows.h>

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>
#include <timezoneapi.h>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::tz_detail
{
namespace
{
constexpr wchar_t ASCII_LIMIT = 0x7F;
}

Result<std::string> zoneNameFromWindowsKey(std::wstring_view key)
{
  if (key.empty()) {
    return fail(
        time_errors::TZDATA_UNAVAILABLE,
        "GetDynamicTimeZoneInformation returned an empty time zone key");
  }
  auto ascii = std::string{};
  for (const auto unit : key) {
    if (unit > ASCII_LIMIT) {
      return fail(time_errors::UNKNOWN_TIME_ZONE, "non-ASCII time zone key");
    }
    ascii.push_back(static_cast<char>(unit));
  }
  const auto iana = ianaZoneForWindowsKey(ascii);
  if (!iana) {
    return fail(time_errors::UNKNOWN_TIME_ZONE, ascii);
  }
  return std::string{*iana};
}

Result<std::string> currentZoneNameIn(const ZoneEnvironment& environment)
{
  if (environment.tz) {
    return zoneNameFromTz(*environment.tz);
  }
  auto information = DYNAMIC_TIME_ZONE_INFORMATION{};
  if (GetDynamicTimeZoneInformation(&information) == TIME_ZONE_ID_INVALID) {
    return fail(time_errors::TZDATA_UNAVAILABLE,
                "GetDynamicTimeZoneInformation failed");
  }
  auto key = std::wstring{};
  for (const auto unit : information.TimeZoneKeyName) {
    if (unit == 0) {
      break;
    }
    key.push_back(unit);
  }
  return zoneNameFromWindowsKey(key);
}

Result<std::string> currentZoneName()
{
  auto tz = environmentText("TZ");
  if (!tz) {
    return tl::unexpected{tz.error()};
  }
  return currentZoneNameIn({.tz = std::move(*tz)});
}

Result<std::vector<std::uint8_t>> systemZoneData(const ZoneEnvironment&,
                                                 std::string_view ianaName)
{
  return zoneDataFromTzdata(bundledTzdata(), ianaName);
}
}
