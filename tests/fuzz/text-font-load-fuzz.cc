#include "text/font-errors.hxx"
#include "text/font-face.hxx"
#include "text/rasterize-glyph.hxx"
#include "text/shape-run.hxx"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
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
constexpr auto FIXED_HEADER_BYTES = std::size_t{7};
constexpr auto AXIS_ENTRY_BYTES = std::size_t{9};
constexpr auto AXIS_COUNT_MODULUS =
    static_cast<std::uint8_t>(nacar::text::fonts::MAX_FONT_AXES + 2);
constexpr auto SLANT_MODULUS = std::uint8_t{3};
constexpr auto DECLARED_TAGS =
    std::array<std::uint32_t, 4>{0x77676874, 0x6974616C, 0x736C6E74,
                                 0x6F70737A};
constexpr auto PREVIOUS_TAG_SELECTOR = std::uint8_t{4};

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

std::uint32_t readLittleEndian(const std::uint8_t* bytes, std::size_t count)
{
  auto value = std::uint32_t{0};
  for (auto index = std::size_t{0}; index < count; ++index) {
    value |= static_cast<std::uint32_t>(bytes[index]) << (8U * index);
  }
  return value;
}

std::uint32_t axisTag(const std::uint8_t* entry, std::uint32_t previous)
{
  const auto selector = entry[0];
  if (selector < DECLARED_TAGS.size()) {
    return DECLARED_TAGS[selector];
  }
  if (selector == PREVIOUS_TAG_SELECTOR) {
    return previous;
  }
  return readLittleEndian(entry + 1, 4);
}

bool decodeAxes(std::span<const std::uint8_t> entries,
                nacar::text::fonts::FontFile& file)
{
  auto invalid = file.axisCount > nacar::text::fonts::MAX_FONT_AXES;
  auto previous = DECLARED_TAGS.front();
  for (auto index = std::size_t{0}; index < file.axisCount; ++index) {
    const auto* entry = entries.data() + index * AXIS_ENTRY_BYTES;
    const auto tag = axisTag(entry, previous);
    const auto value = std::bit_cast<float>(readLittleEndian(entry + 5, 4));
    if (!std::isfinite(value)) {
      invalid = true;
    }
    if (index < nacar::text::fonts::MAX_FONT_AXES) {
      for (auto earlier = std::size_t{0}; earlier < index; ++earlier) {
        if (file.axes[earlier].tag == tag) {
          invalid = true;
        }
      }
      file.axes[index] =
          nacar::text::fonts::FontAxisValue{.tag = tag, .value = value};
    }
    previous = tag;
  }
  return invalid;
}

bool expectedFailure(const auto& error)
{
  return nacar::is(error, nacar::font_errors::EMPTY_DATA) ||
         nacar::is(error, nacar::font_errors::NOT_A_FONT) ||
         nacar::is(error, nacar::font_errors::FACE_INDEX_OUT_OF_RANGE) ||
         nacar::is(error, nacar::font_errors::NAMED_INSTANCE_OUT_OF_RANGE) ||
         nacar::is(error, nacar::font_errors::TOO_MANY_AXES) ||
         nacar::is(error, nacar::font_errors::UNKNOWN_AXIS) ||
         nacar::is(error, nacar::font_errors::DUPLICATE_AXIS) ||
         nacar::is(error, nacar::font_errors::INVALID_AXIS_VALUE) ||
         nacar::is(error, nacar::font_errors::VARIATION_FAILED);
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
  if (size < FIXED_HEADER_BYTES) {
    return 0;
  }
  const auto axisCount =
      static_cast<std::uint8_t>(data[6] % AXIS_COUNT_MODULUS);
  const auto axisBytes = static_cast<std::size_t>(axisCount) * AXIS_ENTRY_BYTES;
  if (size < FIXED_HEADER_BYTES + axisBytes) {
    return 0;
  }

  auto file = nacar::text::fonts::FontFile{};
  file.faceIndex = static_cast<std::uint32_t>(data[0]) % FACE_INDEX_MODULUS;
  file.namedInstance =
      static_cast<std::uint16_t>(readLittleEndian(data + 1, 2));
  file.requestedWeight =
      static_cast<std::uint16_t>(readLittleEndian(data + 3, 2));
  file.requestedSlant = static_cast<nacar::text::fonts::Slant>(
      static_cast<std::uint8_t>(data[5] % SLANT_MODULUS));
  file.axisCount = axisCount;
  const auto invalid =
      decodeAxes(std::span{data + FIXED_HEADER_BYTES, axisBytes}, file);

  const auto font =
      std::as_bytes(std::span{data + FIXED_HEADER_BYTES + axisBytes,
                              size - FIXED_HEADER_BYTES - axisBytes});
  auto face = nacar::text::FontFace::load(font, file);
  if (!face) {
    require(expectedFailure(face.error()));
    return 0;
  }
  require(!invalid);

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
