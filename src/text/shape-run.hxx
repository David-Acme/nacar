#pragma once

#include "text/font-face.hxx"

#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string_view>
#include <vector>

struct hb_buffer_t;

namespace nacar::text
{
enum class TextDirection : std::uint8_t
{
  ltr,
  rtl
};

struct OpenTypeFeature
{
  std::string_view tag;
  std::uint32_t value;
};

struct ShapeRunParams
{
  FontFace& face;
  double sizePx;
  std::string_view text;
  TextDirection direction;
  std::string_view script;
  std::string_view language;
  std::span<const OpenTypeFeature> features;
};

struct ShapedGlyph
{
  std::uint32_t glyphId;
  std::uint32_t cluster;
  std::int32_t xAdvance;
  std::int32_t yAdvance;
  std::int32_t xOffset;
  std::int32_t yOffset;
};

struct HarfBuzzBufferDeleter
{
  void operator()(hb_buffer_t* buffer) const noexcept;
};

class ShapeScratch
{
public:
  ShapeScratch();
  ShapeScratch(ShapeScratch&& other) noexcept;
  ShapeScratch& operator=(ShapeScratch&& other) noexcept;
  ShapeScratch(const ShapeScratch&) = delete;
  ShapeScratch& operator=(const ShapeScratch&) = delete;
  ~ShapeScratch();

  hb_buffer_t* harfBuzzBuffer() const noexcept;

private:
  std::unique_ptr<hb_buffer_t, HarfBuzzBufferDeleter> buffer_;
};

struct ShapeRunOutput
{
  ShapeScratch& scratch;
  std::vector<ShapedGlyph>& glyphs;
};

Result<std::vector<ShapedGlyph>> shapeRun(const ShapeRunParams& params);
Result<void> shapeRunInto(const ShapeRunParams& params, ShapeRunOutput output);
}
