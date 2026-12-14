#include "base/text/map-text.hxx"

#include <cstddef>
#include <limits>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <string>
#include <string_view>
#include <utf8proc.h>
#include <vector>

namespace nacar::text_detail
{
namespace
{
struct Utf8procFree
{
  void operator()(utf8proc_uint8_t* buffer) const noexcept
  {
    utf8proc_free(buffer);
  }
};
}

Result<std::string> mapText(std::string_view text, unsigned int options,
                            MapFunction map)
{
  if (text.size() >
      static_cast<std::size_t>(std::numeric_limits<utf8proc_ssize_t>::max())) {
    return fail(text_errors::NORMALIZATION_FAILED);
  }
  const auto input = std::vector<utf8proc_uint8_t>(text.begin(), text.end());
  utf8proc_uint8_t* raw = nullptr;
  const auto length =
      map(input.data(), static_cast<utf8proc_ssize_t>(input.size()), &raw,
          options);
  const auto buffer = std::unique_ptr<utf8proc_uint8_t, Utf8procFree>{raw};
  if (length < 0 || raw == nullptr) {
    return fail(text_errors::NORMALIZATION_FAILED);
  }
  return std::string(raw, raw + length);
}
}
