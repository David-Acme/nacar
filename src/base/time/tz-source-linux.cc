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
namespace
{
constexpr std::string_view ZONEINFO_MARKER = "zoneinfo/";
}

Result<std::string> currentZoneNameIn(const ZoneEnvironment& environment)
{
  if (environment.tz) {
    return zoneNameFromTz(*environment.tz);
  }
  auto error = std::error_code{};
  const auto target =
      std::filesystem::read_symlink(environment.root / "etc/localtime", error);
  if (error) {
    return fail(time_errors::TZDATA_UNAVAILABLE,
                "/etc/localtime is missing or is not a symbolic link");
  }
  const auto text = target.generic_string();
  const auto marker = text.rfind(ZONEINFO_MARKER);
  if (marker == std::string::npos) {
    return fail(time_errors::TZDATA_UNAVAILABLE,
                "/etc/localtime does not point into a zoneinfo directory");
  }
  return validatedZoneName(
      std::string_view{text}.substr(marker + ZONEINFO_MARKER.size()));
}

Result<std::string> currentZoneName()
{
  return currentZoneNameIn(processEnvironment());
}

Result<std::vector<std::uint8_t>>
systemZoneData(const ZoneEnvironment& environment, std::string_view ianaName)
{
  auto error = std::error_code{};
  const auto zoneinfo = environment.tzdir
                            ? std::filesystem::path{*environment.tzdir}
                            : environment.root / "usr/share/zoneinfo";
  if (!std::filesystem::is_directory(zoneinfo, error)) {
    return fail(time_errors::TZDATA_UNAVAILABLE, zoneinfo.string());
  }
  const auto file = zoneinfo / std::filesystem::path{ianaName};
  if (!std::filesystem::is_regular_file(file, error)) {
    return fail(time_errors::UNKNOWN_TIME_ZONE, std::string{ianaName});
  }
  return readZoneFile(file);
}
}
