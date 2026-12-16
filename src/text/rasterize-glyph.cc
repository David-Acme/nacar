#include "text/rasterize-glyph.hxx"

#include "text/font-errors.hxx"
#include "text/font-face.hxx"

#include <algorithm>
#include <cstddef>
#include <freetype/freetype.h>
#include <freetype/ftoutln.h>
#include <freetype/fttypes.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <tl/expected.hpp>
#include <vector>

namespace nacar::text
{
namespace
{
constexpr FT_UInt SCREEN_DPI = 72;
constexpr std::uint32_t MAX_SUBPIXEL_X = 3;
constexpr FT_Pos QUARTER_PIXEL_26_6 = 16;
}

Result<GlyphBitmap> rasterizeGlyph(const RasterizeGlyphParams& params)
{
  const auto scale = fontScaleFromPixels(params.sizePx);
  if (!scale) {
    return tl::unexpected<Error>{scale.error()};
  }
  if (params.glyphId >= params.face.metrics().glyphCount) {
    return fail(font_errors::UNKNOWN_GLYPH);
  }
  if (params.subpixelX > MAX_SUBPIXEL_X) {
    return fail(font_errors::INVALID_SUBPIXEL);
  }

  const auto face = params.face.freeTypeFace();
  if (FT_Set_Char_Size(face, scale.value(), scale.value(), SCREEN_DPI,
                       SCREEN_DPI) != 0) {
    return fail(font_errors::RASTERIZE_FAILED);
  }
  if (FT_Load_Glyph(face, params.glyphId,
                    FT_LOAD_DEFAULT | FT_LOAD_NO_BITMAP) != 0) {
    return fail(font_errors::RASTERIZE_FAILED);
  }
  FT_Outline_Translate(&face->glyph->outline,
                       static_cast<FT_Pos>(params.subpixelX) *
                           QUARTER_PIXEL_26_6,
                       0);
  if (FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL) != 0) {
    return fail(font_errors::RASTERIZE_FAILED);
  }

  const auto& slot = *face->glyph;
  const auto& source = slot.bitmap;
  if (source.pitch < 0) {
    return fail(font_errors::RASTERIZE_FAILED);
  }
  const auto pitch = static_cast<unsigned int>(source.pitch);
  if (pitch < source.width) {
    return fail(font_errors::RASTERIZE_FAILED);
  }

  auto bitmap = GlyphBitmap{.width = source.width,
                            .height = source.rows,
                            .bearingX = slot.bitmap_left,
                            .bearingY = slot.bitmap_top,
                            .pitch = source.width,
                            .bytes = {}};
  const auto width = static_cast<std::size_t>(source.width);
  bitmap.bytes.resize(width * source.rows);
  for (unsigned int row = 0; row < source.rows; ++row) {
    const auto* from = source.buffer + static_cast<std::size_t>(row) * pitch;
    std::copy_n(from, width,
                bitmap.bytes.data() + static_cast<std::size_t>(row) * width);
  }
  return bitmap;
}
}
