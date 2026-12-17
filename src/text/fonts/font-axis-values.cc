#include "text/fonts/font-axis-values.hxx"

#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <algorithm>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::text::fonts
{
namespace
{
constexpr auto E_NOTIMPL_HRESULT = static_cast<std::int32_t>(0x80004001U);
constexpr auto LOW_BYTE_MASK = std::uint32_t{0xFFU};
constexpr auto SECOND_BYTE_MASK = std::uint32_t{0xFF00U};
}

std::uint32_t directWriteTagToOpenType(std::uint32_t directWriteTag)
{
  return ((directWriteTag & LOW_BYTE_MASK) << 24U) |
         ((directWriteTag & SECOND_BYTE_MASK) << 8U) |
         ((directWriteTag >> 8U) & SECOND_BYTE_MASK) | (directWriteTag >> 24U);
}

bool platformReportsNoAxisValues(std::int32_t hresult)
{
  return hresult == E_NOTIMPL_HRESULT;
}

Result<void> convertAxisValues(std::span<const RawAxisValue> raw, FontFile& out)
{
  if (raw.size() > MAX_FONT_AXES) {
    return fail(text_errors::TOO_MANY_AXES);
  }
  out.axisCount = static_cast<std::uint8_t>(raw.size());
  std::ranges::transform(raw, out.axes.begin(), [](const RawAxisValue& axis) {
    return FontAxisValue{.tag = directWriteTagToOpenType(axis.directWriteTag),
                         .value = axis.value};
  });
  return {};
}
}
