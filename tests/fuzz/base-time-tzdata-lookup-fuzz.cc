#include "base/time/packed-tzdata.hxx"
#include "base/time/tz-source.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <span>
#include <string>
#include <string_view>

namespace
{
using Bytes = std::span<const std::uint8_t>;

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

bool isSliceOf(Bytes slice, Bytes whole)
{
  if (slice.empty()) {
    return true;
  }
  const auto less = std::less<const std::uint8_t*>{};
  return !less(slice.data(), whole.data()) &&
         !less(whole.data() + whole.size(), slice.data() + slice.size());
}

void requireLookup(Bytes tzdata, std::string_view name)
{
  const auto parsed = nacar::tz_detail::parsePackedTzdata(tzdata);
  const auto data = nacar::tz_detail::zoneDataFromTzdata(tzdata, name);
  if (!parsed) {
    require(!data.has_value());
    require(nacar::is(data.error(), nacar::time_errors::INVALID_PACKED_TZDATA));
    return;
  }
  const auto zone = nacar::tz_detail::findZone(*parsed, name);
  if (!zone) {
    require(!data.has_value());
    require(nacar::is(data.error(), nacar::time_errors::UNKNOWN_TIME_ZONE));
    return;
  }
  require(data.has_value());
  require(std::ranges::equal(*data, *zone));
  require(isSliceOf(*zone, tzdata));
  require(std::ranges::any_of(parsed->zones,
                              [name, zone](
                                  const nacar::tz_detail::PackedZone& entry) {
                                return entry.name == name &&
                                       entry.length == zone->size();
                              }));
}

std::size_t nameSizeOf(Bytes input)
{
  return input.empty() ? std::size_t{0}
                       : std::min(std::size_t{input.front()}, input.size() - 1);
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto input = Bytes{data, size};
  const auto header = std::min(std::size_t{1}, input.size());
  const auto nameSize = nameSizeOf(input);
  const auto nameBytes = input.subspan(header, nameSize);
  const auto name = std::string(nameBytes.begin(), nameBytes.end());
  requireLookup(input.subspan(header + nameSize), name);
  return 0;
}
