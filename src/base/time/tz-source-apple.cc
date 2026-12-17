#include "base/time/tz-source.hxx"

#include <CoreFoundation/CoreFoundation.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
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
  auto environment = processEnvironment();
  if (!environment) {
    return tl::unexpected{environment.error()};
  }
  return currentZoneNameIn(*environment);
}

Result<std::vector<std::uint8_t>>
systemZoneData(const ZoneEnvironment& environment, std::string_view ianaName)
{
  for (const auto directory : SYSTEM_ZONEINFO) {
    if (const auto file =
            systemZoneFile(environment.root / directory, ianaName)) {
      return readZoneFile(*file);
    }
  }
  return zoneDataFromTzdata(bundledTzdata(), ianaName);
}
}
