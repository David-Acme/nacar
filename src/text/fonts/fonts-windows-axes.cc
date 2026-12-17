#include "text/fonts/fonts-windows-axes.hxx"

#include "text/fonts/font-axis-values.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"
#include "text/fonts/fonts-windows-com.hxx"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <dwrite_3.h>
#include <nacar/base/error/result.hxx>
#include <span>
#include <unknwnbase.h>
#include <vector>

namespace nacar::text::fonts::dwrite
{
Result<void> axesOf(IDWriteFontFace* face, FontFile& out)
{
  auto* face5Raw = static_cast<IDWriteFontFace5*>(nullptr);
  if (auto ok = checked(face->QueryInterface(&face5Raw),
                        "IDWriteFontFace::QueryInterface IDWriteFontFace5");
      !ok) {
    return ok;
  }
  const auto face5 = adopt(face5Raw);

  const auto count = face5->GetFontAxisValueCount();
  if (count > MAX_FONT_AXES) {
    return fail(text_errors::TOO_MANY_AXES);
  }
  if (count == 0) {
    out.axisCount = 0;
    return {};
  }
  constexpr auto UNSET_AXIS =
      DWRITE_FONT_AXIS_VALUE{.axisTag = DWRITE_FONT_AXIS_TAG_WEIGHT,
                             .value = 0.0F};
  auto values = std::vector<DWRITE_FONT_AXIS_VALUE>(count, UNSET_AXIS);
  const auto hr = face5->GetFontAxisValues(values.data(), count);
  if (platformReportsNoAxisValues(hr)) {
    out.axisCount = 0;
    return {};
  }
  if (auto ok = checked(hr, "IDWriteFontFace5::GetFontAxisValues"); !ok) {
    return ok;
  }
  auto raw = std::array<RawAxisValue, MAX_FONT_AXES>{};
  std::ranges::transform(values, raw.begin(),
                         [](const DWRITE_FONT_AXIS_VALUE& axis) {
                           return RawAxisValue{.directWriteTag =
                                                   static_cast<std::uint32_t>(
                                                       axis.axisTag),
                                               .value = axis.value};
                         });
  return convertAxisValues(std::span{raw}.first(count), out);
}
}
