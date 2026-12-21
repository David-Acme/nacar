#include "base/time/tz-source.hxx"

#include <cstdint>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>
#include <system_error>
#include <tl/expected.hpp>
#include <vector>

namespace nacar::tz_detail
{
Result<std::string> currentZoneNameIn(const ZoneEnvironment& environment)
{
  if (environment.tz) {
    return zoneNameFromTz(*environment.tz);
  }
  auto error = std::error_code{};
  const auto link = environment.root / "etc/localtime";
  const auto target = std::filesystem::read_symlink(link, error);
  if (error) {
    if (std::filesystem::is_regular_file(link, error)) {
      return fail(LOCALTIME_IS_FILE, "/etc/localtime is a regular file");
    }
    return fail(time_errors::TZDATA_UNAVAILABLE,
                "/etc/localtime is missing or is neither a symbolic link nor "
                "a regular file");
  }
  const auto text = target.generic_string();
  const auto marker = text.rfind(ZONEINFO_MARKER);
  if (marker == std::string::npos) {
    if (std::filesystem::is_regular_file(link, error)) {
      return fail(
          LOCALTIME_IS_FILE,
          "/etc/localtime links to a file outside a zoneinfo directory");
    }
    return fail(time_errors::TZDATA_UNAVAILABLE,
                "/etc/localtime does not point into a zoneinfo directory");
  }
  return validatedZoneName(
      std::string_view{text}.substr(marker + ZONEINFO_MARKER.size()));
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
  const auto zoneinfo = zoneinfoDirectory(environment);
  if (!std::filesystem::is_directory(zoneinfo, error)) {
    return fail(time_errors::TZDATA_UNAVAILABLE, zoneinfo.string());
  }
  const auto file = systemZoneFile(zoneinfo, ianaName);
  if (!file) {
    return fail(time_errors::UNKNOWN_TIME_ZONE, std::string{ianaName});
  }
  return readZoneFile(*file);
}
}
