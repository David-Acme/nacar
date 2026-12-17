#include "base/text/map-text.hxx"

#include <iterator>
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

utf8proc_ssize_t utf8procMap(const MapCall& call)
{
  return utf8proc_map(call.text, call.length, call.destination, call.options);
}

Result<std::string> mapText(MapTextSpec spec)
{
  const auto input =
      std::vector<utf8proc_uint8_t>(spec.text.begin(), spec.text.end());
  utf8proc_uint8_t* raw = nullptr;
  const auto length = spec.map(MapCall{.text = input.data(),
                                       .length = std::ssize(input),
                                       .destination = &raw,
                                       .options = spec.options});
  const auto buffer = std::unique_ptr<utf8proc_uint8_t, Utf8procFree>{raw};
  if (length < 0 || raw == nullptr) {
    return fail(text_errors::NORMALIZATION_FAILED);
  }
  return std::string(raw, raw + length);
}
}
