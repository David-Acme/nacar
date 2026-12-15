#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/civil-date.hxx>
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
  const auto date = nacar::parseCivilDate(text);
  if (!date) {
    require(nacar::is(date.error(), nacar::time_errors::INVALID_DATE));
    return 0;
  }
  const auto formatted = nacar::formatCivilDate(*date);
  require(formatted.has_value() && *formatted == text);
  const auto again = nacar::parseCivilDate(*formatted);
  require(again.has_value() && *again == *date);
  return 0;
}
