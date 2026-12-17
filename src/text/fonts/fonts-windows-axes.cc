#include "text/fonts/fonts-windows-axes.hxx"

#include "text/fonts/font-axis-values.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-windows-com.hxx"

#include <windows.h>

#include <cstdint>
#include <dwrite_3.h>
#include <nacar/base/error/result.hxx>
#include <unknwnbase.h>
#include <vector>

namespace nacar::text::fonts::dwrite
{
namespace
{
bool isVariableAxis(IDWriteFontResource& resource, std::uint32_t index)
{
  return (static_cast<std::uint32_t>(resource.GetFontAxisAttributes(index)) &
          static_cast<std::uint32_t>(DWRITE_FONT_AXIS_ATTRIBUTES_VARIABLE)) !=
         0U;
}
}

Result<void> axesOf(IDWriteFontFace* face, FontFile& out)
{
  auto* face5Raw = static_cast<IDWriteFontFace5*>(nullptr);
  if (auto ok = checked(face->QueryInterface(&face5Raw),
                        "IDWriteFontFace::QueryInterface IDWriteFontFace5");
      !ok) {
    return ok;
  }
  const auto face5 = adopt(face5Raw);

  out.axisCount = 0;
  if (face5->HasVariations() == 0) {
    return {};
  }
  auto* resourceRaw = static_cast<IDWriteFontResource*>(nullptr);
  if (auto ok = checked(face5->GetFontResource(&resourceRaw),
                        "IDWriteFontFace5::GetFontResource");
      !ok) {
    return ok;
  }
  const auto resource = adopt(resourceRaw);

  const auto count = face5->GetFontAxisValueCount();
  constexpr auto UNSET_AXIS =
      DWRITE_FONT_AXIS_VALUE{.axisTag = DWRITE_FONT_AXIS_TAG_WEIGHT,
                             .value = 0.0F};
  auto values = std::vector<DWRITE_FONT_AXIS_VALUE>(count, UNSET_AXIS);
  const auto hr = face5->GetFontAxisValues(values.data(), count);
  if (platformReportsNoAxisValues(hr)) {
    return {};
  }
  if (auto ok = checked(hr, "IDWriteFontFace5::GetFontAxisValues"); !ok) {
    return ok;
  }
  auto raw = std::vector<RawAxisValue>{};
  raw.reserve(count);
  for (auto index = std::uint32_t{0}; index < count; ++index) {
    if (isVariableAxis(*resource, index)) {
      raw.push_back(RawAxisValue{.directWriteTag = static_cast<std::uint32_t>(
                                     values[index].axisTag),
                                 .value = values[index].value});
    }
  }
  return convertAxisValues(raw, out);
}
}
