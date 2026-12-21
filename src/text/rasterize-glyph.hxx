#pragma once

#include "text/font-face.hxx"

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace nacar::text
{
struct RasterizeGlyphParams
{
  FontFace& face;
  std::uint32_t glyphId = 0;
  double sizePx = 0.0;
  std::uint32_t subpixelX = 0;
};

struct GlyphBitmap
{
  std::uint32_t width;
  std::uint32_t height;
  std::int32_t bearingX;
  std::int32_t bearingY;
  std::uint32_t pitch;
  std::vector<std::uint8_t> bytes;
};

Result<void> rasterizeGlyph(const RasterizeGlyphParams& params,
                            GlyphBitmap& bitmap);
}
