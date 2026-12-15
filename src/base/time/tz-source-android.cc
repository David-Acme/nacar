#include "base/time/packed-tzdata.hxx"
#include "base/time/tz-source.hxx"

#include <array>
#include <cstdint>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <sys/system_properties.h>
#include <system_error>
#include <tl/expected.hpp>
#include <vector>

namespace nacar::tz_detail
{
namespace
{
constexpr auto PACKED_FILES =
    std::array<std::string_view, 2>{"apex/com.android.tzdata/etc/tz/tzdata",
                                    "system/usr/share/zoneinfo/tzdata"};
constexpr const char* TIME_ZONE_PROPERTY = "persist.sys.timezone";
constexpr std::string_view UTC_ZONE_NAME = "UTC";
}

Result<std::string> currentZoneNameIn(const ZoneEnvironment& environment)
{
  if (environment.tz) {
    return zoneNameFromTz(*environment.tz);
  }
  auto value = std::array<char, PROP_VALUE_MAX>{};
  if (__system_property_get(TIME_ZONE_PROPERTY, value.data()) <= 0) {
    return std::string{UTC_ZONE_NAME};
  }
  return validatedZoneName(value.data());
}

Result<std::string> currentZoneName()
{
  return currentZoneNameIn(processEnvironment());
}

Result<std::vector<std::uint8_t>>
systemZoneData(const ZoneEnvironment& environment, std::string_view ianaName)
{
  auto error = std::error_code{};
  for (const auto packed : PACKED_FILES) {
    const auto file = environment.root / packed;
    if (!std::filesystem::is_regular_file(file, error)) {
      continue;
    }
    auto bytes = readZoneFile(file);
    if (!bytes) {
      return tl::unexpected{bytes.error()};
    }
    auto tzdata = parsePackedTzdata(*bytes);
    if (!tzdata) {
      return tl::unexpected{tzdata.error()};
    }
    const auto zone = findZone(*tzdata, ianaName);
    if (!zone) {
      return fail(time_errors::UNKNOWN_TIME_ZONE, std::string{ianaName});
    }
    return std::vector<std::uint8_t>(zone->begin(), zone->end());
  }
  return fail(time_errors::TZDATA_UNAVAILABLE, "no packed time zone file");
}
}
