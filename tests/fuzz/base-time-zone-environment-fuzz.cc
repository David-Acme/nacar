#include "base/time/tz-source.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>

namespace
{
constexpr std::uint8_t HAS_TZ = 0x01;
constexpr std::uint8_t HAS_TZDIR = 0x02;
constexpr char FIELD_SEPARATOR = '\0';

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

std::string_view takeField(std::string_view& rest)
{
  const auto end = rest.find(FIELD_SEPARATOR);
  const auto field = rest.substr(0, end);
  rest.remove_prefix(end == std::string_view::npos ? rest.size() : end + 1);
  return field;
}

nacar::tz_detail::ZoneEnvironment environmentFrom(std::string_view input)
{
  auto flags = std::uint8_t{0};
  if (!input.empty()) {
    flags = static_cast<std::uint8_t>(input.front());
    input.remove_prefix(1);
  }
  auto environment = nacar::tz_detail::ZoneEnvironment{
      .root = std::filesystem::path{std::string{takeField(input)}}};
  const auto tz = takeField(input);
  const auto tzdir = takeField(input);
  if ((flags & HAS_TZ) != 0) {
    environment.tz = std::string{tz};
  }
  if ((flags & HAS_TZDIR) != 0) {
    environment.tzdir = std::string{tzdir};
  }
  return environment;
}

void checkEnvironment(std::string_view input)
{
  const auto environment = environmentFrom(input);
  const auto zone = nacar::tz_detail::currentZoneNameIn(environment);
  if (zone) {
    if (!environment.tz) {
      require(nacar::tz_detail::isValidZoneName(*zone));
    }
  }
  else {
    require(
        nacar::is(zone.error(), nacar::time_errors::TZDATA_UNAVAILABLE) ||
        nacar::is(zone.error(), nacar::time_errors::INVALID_TIME_ZONE_NAME) ||
        nacar::is(zone.error(), nacar::tz_detail::LOCALTIME_IS_FILE));
  }
  if (environment.tz) {
    require(zone == nacar::tz_detail::zoneNameFromTz(*environment.tz));
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::string(data, data + size);
  checkEnvironment(bytes);
  return 0;
}
