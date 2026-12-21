#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>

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
  const auto text = std::string(data, data + size);
  const auto instant = nacar::parseInstant(text);
  if (!instant) {
    require(
        nacar::is(instant.error(), nacar::time_errors::INVALID_INSTANT) ||
        nacar::is(instant.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
    return 0;
  }
  const auto first = nacar::formatInstant(*instant);
  require(first.has_value());
  const auto again = nacar::parseInstant(*first);
  require(again.has_value() && *again == *instant);
  const auto second = nacar::formatInstant(*again);
  require(second.has_value() && *second == *first);
  return 0;
}
