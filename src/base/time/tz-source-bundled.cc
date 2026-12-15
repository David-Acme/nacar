#include "base/time/packed-tzdata.hxx"
#include "base/time/tz-source.hxx"

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <span>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <vector>

namespace nacar::tz_detail
{
Result<std::vector<std::uint8_t>> bundledZoneData(std::string_view ianaName)
{
  const auto tzdata = parsePackedTzdata(bundledTzdata());
  if (!tzdata) {
    return tl::unexpected{tzdata.error()};
  }
  const auto zone = findZone(*tzdata, ianaName);
  if (!zone) {
    return fail(time_errors::UNKNOWN_TIME_ZONE, std::string{ianaName});
  }
  return std::vector<std::uint8_t>(zone->begin(), zone->end());
}
}
