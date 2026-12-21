#include "base/time/tz-source-android.hxx"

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

void copyPropertyValue(void* cookie, const char*, const char* value,
                       std::uint32_t)
{
  static_cast<std::string*>(cookie)->assign(value);
}
}

std::optional<std::string> systemPropertyValue(const char* name)
{
  const auto* property = __system_property_find(name);
  if (property == nullptr) {
    return std::nullopt;
  }
  auto value = std::string{};
  __system_property_read_callback(property, copyPropertyValue, &value);
  return value;
}

Result<std::string> currentZoneNameIn(const ZoneEnvironment& environment)
{
  if (environment.tz) {
    return zoneNameFromTz(*environment.tz);
  }
  const auto value = systemPropertyValue(TIME_ZONE_PROPERTY);
  if (!value || value->empty()) {
    return std::string{UTC_ZONE_NAME};
  }
  return validatedZoneName(*value);
}

Result<std::string> currentZoneName()
{
  auto environment = processEnvironment();
  if (!environment) {
    return tl::unexpected{environment.error()};
  }
  return currentZoneNameIn(*environment);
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
