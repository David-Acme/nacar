#include "base/time/packed-tzdata.hxx"
#include "base/time/tzif.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string_view>

namespace
{
void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::span<const std::uint8_t>{data, size};
  const auto tzdata = nacar::tz_detail::parsePackedTzdata(bytes);
  if (!tzdata) {
    return 0;
  }
  for (const auto& zone : tzdata->zones) {
    const auto blob = nacar::tz_detail::findZone(*tzdata, zone.name);
    if (!blob || blob->size() != zone.length) {
      std::abort();
    }
    static_cast<void>(nacar::tz_detail::parseTzif(*blob));
  }
  static_cast<void>(
      nacar::tz_detail::findZone(*tzdata, std::string_view{"Europe/London"}));
  static_cast<void>(nacar::tz_detail::findZone(*tzdata, std::string_view{""}));
  return 0;
}
