#pragma once

#include "text/fonts/font-query.hxx"

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::text::fonts
{
struct RawAxisValue
{
  std::uint32_t directWriteTag = 0;
  float value = 0.0F;
};

std::uint32_t directWriteTagToOpenType(std::uint32_t directWriteTag);
bool platformReportsNoAxisValues(std::int32_t hresult);
Result<void> convertAxisValues(std::span<const RawAxisValue> raw,
                               FontFile& out);
}
