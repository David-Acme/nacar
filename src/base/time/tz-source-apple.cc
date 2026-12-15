#include "base/time/tz-source.hxx"

#include <CoreFoundation/CoreFoundation.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace nacar::tz_detail
{
namespace
{
constexpr auto SYSTEM_ZONEINFO =
    std::array<std::string_view, 2>{"var/db/timezone/zoneinfo",
                                    "usr/share/zoneinfo"};
constexpr std::size_t NAME_BUFFER_SIZE = 256;
}

Result<std::string> currentZoneNameIn(const ZoneEnvironment& environment)
{
  if (environment.tz) {
    return zoneNameFromTz(*environment.tz);
  }
  const auto system = CFTimeZoneCopySystem();
  if (system == nullptr) {
    return fail(time_errors::TZDATA_UNAVAILABLE, "no system time zone");
  }
  auto buffer = std::array<char, NAME_BUFFER_SIZE>{};
  const auto copied =
      CFStringGetCString(CFTimeZoneGetName(system), buffer.data(),
                         static_cast<CFIndex>(buffer.size()),
                         kCFStringEncodingUTF8);
  CFRelease(system);
  if (copied == 0) {
    return fail(time_errors::TZDATA_UNAVAILABLE,
                "system time zone has no name");
  }
  return validatedZoneName(buffer.data());
}

Result<std::string> currentZoneName()
{
  return currentZoneNameIn(processEnvironment());
}

Result<std::vector<std::uint8_t>>
systemZoneData(const ZoneEnvironment& environment, std::string_view ianaName)
{
  auto error = std::error_code{};
  for (const auto directory : SYSTEM_ZONEINFO) {
    const auto file =
        environment.root / directory / std::filesystem::path{ianaName};
    if (std::filesystem::is_regular_file(file, error)) {
      return readZoneFile(file);
    }
  }
  return zoneDataFromTzdata(bundledTzdata(), ianaName);
}
}
