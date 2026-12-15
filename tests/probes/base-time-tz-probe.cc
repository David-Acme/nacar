#include "base/time/tz-source.hxx"

#include <cstdio>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>

namespace
{
constexpr std::string_view EXPECTED_ZONE = "Asia/Tokyo";
constexpr std::string_view EMPTY_TZ_ZONE = "UTC";

void report(const std::string& line)
{
  static_cast<void>(std::fwrite(line.data(), 1, line.size(), stdout));
  static_cast<void>(std::fwrite(line.data(), 1, line.size(), stderr));
}
}

int main(int argc, char* const* argv)
{
  if (argc != 2) {
    return 2;
  }
  const auto scenario = std::string_view{argv[1]};
  if (scenario == "control") {
    return 0;
  }
  if (scenario == "tz-environment") {
    const auto zone = nacar::tz_detail::currentZoneName();
    if (!zone || *zone != EXPECTED_ZONE) {
      return 1;
    }
    report(*zone + "\n");
    return 0;
  }
  if (scenario == "tz-invalid") {
    const auto zone = nacar::tz_detail::currentZoneName();
    if (zone ||
        !nacar::is(zone.error(), nacar::time_errors::INVALID_TIME_ZONE_NAME)) {
      return 1;
    }
    report("invalid\n");
    return 0;
  }
  if (scenario == "tz-empty") {
    const auto zone = nacar::tz_detail::currentZoneName();
    if (!zone || *zone != EMPTY_TZ_ZONE) {
      return 1;
    }
    report(*zone + "\n");
    return 0;
  }
  return 2;
}
