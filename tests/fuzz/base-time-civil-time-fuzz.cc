#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/civil-time.hxx>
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
  const auto time = nacar::parseCivilTime(text);
  if (!time) {
    require(nacar::is(time.error(), nacar::time_errors::INVALID_TIME));
    return 0;
  }
  const auto formatted = nacar::formatCivilTime(*time);
  require(formatted.has_value() && *formatted == text);
  const auto again = nacar::parseCivilTime(*formatted);
  require(again.has_value());
  const auto second = nacar::formatCivilTime(*again);
  require(second.has_value() && *second == *formatted);
  return 0;
}
