#include "text/font-errors.hxx"
#include "text/font-face.hxx"
#include "text/rasterize-glyph.hxx"
#include "text/shape-run.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <span>
#include <string_view>

namespace
{
constexpr auto FACE_INDEX_MODULUS = std::uint32_t{3};
constexpr auto MAX_RASTER_GLYPHS = std::uint32_t{16};
constexpr auto FUZZ_SIZE_PX = 16.0;
constexpr auto SAMPLE_TEXT =
    std::string_view{"AV fi To x\xCC\x81 \xD7\x90\xD7\x91"};
constexpr auto SAMPLE_SCRIPT = std::string_view{"Latn"};
constexpr auto SAMPLE_LANGUAGE = std::string_view{"en"};

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

void checkRaster(nacar::text::FontFace& face, std::uint32_t glyphId)
{
  auto bitmap = nacar::text::GlyphBitmap{};
  const auto rasterized = nacar::text::rasterizeGlyph(
      nacar::text::RasterizeGlyphParams{.face = face,
                                        .glyphId = glyphId,
                                        .sizePx = FUZZ_SIZE_PX},
      bitmap);
  if (!rasterized) {
    require(
        nacar::is(rasterized.error(), nacar::font_errors::RASTERIZE_FAILED));
    return;
  }
  require(bitmap.pitch == bitmap.width);
  require(bitmap.bytes.size() ==
          static_cast<std::size_t>(bitmap.width) * bitmap.height);
}

void checkShape(nacar::text::FontFace& face,
                nacar::text::TextDirection direction)
{
  const auto run = nacar::text::shapeRun(
      nacar::text::ShapeRunParams{.face = face,
                                  .sizePx = FUZZ_SIZE_PX,
                                  .text = SAMPLE_TEXT,
                                  .direction = direction,
                                  .script = SAMPLE_SCRIPT,
                                  .language = SAMPLE_LANGUAGE,
                                  .features = {}});
  if (!run) {
    require(nacar::is(run.error(), nacar::font_errors::SHAPE_FAILED));
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  if (size == 0) {
    return 0;
  }
  const auto faceIndex =
      static_cast<std::uint32_t>(data[0]) % FACE_INDEX_MODULUS;
  const auto bytes = std::as_bytes(std::span{data + 1, size - 1});
  auto file = nacar::text::fonts::FontFile{};
  file.faceIndex = faceIndex;
  auto face = nacar::text::FontFace::load(bytes, file);
  if (!face) {
    require(
        nacar::is(face.error(), nacar::font_errors::EMPTY_DATA) ||
        nacar::is(face.error(), nacar::font_errors::NOT_A_FONT) ||
        nacar::is(face.error(), nacar::font_errors::FACE_INDEX_OUT_OF_RANGE));
    return 0;
  }

  const auto glyphCount = face->metrics().glyphCount;
  const auto glyphLimit = std::min(glyphCount, MAX_RASTER_GLYPHS);
  for (auto glyphId = std::uint32_t{0}; glyphId < glyphLimit; ++glyphId) {
    checkRaster(face.value(), glyphId);
  }
  if (glyphCount > 0) {
    checkRaster(face.value(), glyphCount - 1);
  }

  checkShape(face.value(), nacar::text::TextDirection::ltr);
  checkShape(face.value(), nacar::text::TextDirection::rtl);
  return 0;
}
