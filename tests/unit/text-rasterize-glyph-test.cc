#include "text-test-font.hxx"
#include "text/font-errors.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/rasterize-glyph.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <freetype/freetype.h>
#include <freetype/ftimage.h>
#include <freetype/ftoutln.h>
#include <freetype/fttypes.h>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

using Catch::Generators::from_range;
using nacar::text::FontFace;
using nacar::text::GlyphBitmap;
using nacar::text::RasterizeGlyphParams;

namespace
{
constexpr std::uint32_t GLYPH_SPACE = 1;
constexpr std::uint32_t GLYPH_A = 34;
constexpr std::uint32_t GLYPH_V = 55;
constexpr std::uint32_t GLYPH_ACUTE_COMB = 205;
constexpr std::uint32_t GLYPH_LIGATURE_FI = 400;
constexpr std::uint32_t GLYPH_ALEF = 322;
constexpr std::uint32_t GLYPH_E_ACUTE = 169;

struct RasterCase
{
  std::uint32_t glyphId;
  double sizePx;
  std::uint32_t width;
  std::uint32_t height;
  std::int32_t bearingX;
  std::int32_t bearingY;
  std::uint64_t checksum;
};

constexpr auto RASTER_CASES = std::array<RasterCase, 14>{
    RasterCase{.glyphId = GLYPH_A,
               .sizePx = 16.0,
               .width = 11,
               .height = 12,
               .bearingX = 0,
               .bearingY = 12,
               .checksum = 0x5a2005fb24544481},
    RasterCase{.glyphId = GLYPH_V,
               .sizePx = 16.0,
               .width = 11,
               .height = 12,
               .bearingX = 0,
               .bearingY = 12,
               .checksum = 0x7c67f5e32ad72ca9},
    RasterCase{.glyphId = GLYPH_SPACE,
               .sizePx = 16.0,
               .width = 0,
               .height = 0,
               .bearingX = 0,
               .bearingY = 0,
               .checksum = 0xcbf29ce484222325},
    RasterCase{.glyphId = GLYPH_E_ACUTE,
               .sizePx = 16.0,
               .width = 9,
               .height = 13,
               .bearingX = 0,
               .bearingY = 13,
               .checksum = 0x1ad7f2a2e8196d96},
    RasterCase{.glyphId = GLYPH_ACUTE_COMB,
               .sizePx = 16.0,
               .width = 5,
               .height = 4,
               .bearingX = -6,
               .bearingY = 13,
               .checksum = 0xa82c11ac56a08887},
    RasterCase{.glyphId = GLYPH_LIGATURE_FI,
               .sizePx = 16.0,
               .width = 9,
               .height = 12,
               .bearingX = 0,
               .bearingY = 12,
               .checksum = 0xbf840f1c4d20a129},
    RasterCase{.glyphId = GLYPH_ALEF,
               .sizePx = 16.0,
               .width = 9,
               .height = 9,
               .bearingX = 1,
               .bearingY = 9,
               .checksum = 0xbf54ca57946f6d70},
    RasterCase{.glyphId = GLYPH_A,
               .sizePx = 24.0,
               .width = 17,
               .height = 18,
               .bearingX = 0,
               .bearingY = 18,
               .checksum = 0x98a22a9cd2ad92ed},
    RasterCase{.glyphId = GLYPH_V,
               .sizePx = 24.0,
               .width = 17,
               .height = 18,
               .bearingX = 0,
               .bearingY = 18,
               .checksum = 0x905ad913b216051f},
    RasterCase{.glyphId = GLYPH_SPACE,
               .sizePx = 24.0,
               .width = 0,
               .height = 0,
               .bearingX = 0,
               .bearingY = 0,
               .checksum = 0xcbf29ce484222325},
    RasterCase{.glyphId = GLYPH_E_ACUTE,
               .sizePx = 24.0,
               .width = 13,
               .height = 19,
               .bearingX = 1,
               .bearingY = 19,
               .checksum = 0x5f711d3489257f42},
    RasterCase{.glyphId = GLYPH_ACUTE_COMB,
               .sizePx = 24.0,
               .width = 6,
               .height = 6,
               .bearingX = -8,
               .bearingY = 19,
               .checksum = 0x5dc72c67e689e8b3},
    RasterCase{.glyphId = GLYPH_LIGATURE_FI,
               .sizePx = 24.0,
               .width = 13,
               .height = 18,
               .bearingX = 0,
               .bearingY = 18,
               .checksum = 0xa7945ed7c62ff43d},
    RasterCase{.glyphId = GLYPH_ALEF,
               .sizePx = 24.0,
               .width = 12,
               .height = 13,
               .bearingX = 2,
               .bearingY = 13,
               .checksum = 0xa752c13966d95e2b},
};

nacar::Result<GlyphBitmap> rasterize(const RasterizeGlyphParams& params)
{
  auto bitmap = GlyphBitmap{};
  return nacar::text::rasterizeGlyph(params, bitmap).map([&bitmap] {
    return std::move(bitmap);
  });
}

std::uint64_t fnv1a(const std::vector<std::uint8_t>& bytes)
{
  auto hash = std::uint64_t{14695981039346656037ULL};
  for (const auto byte : bytes) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  }
  return hash;
}

FontFace loadTestFace()
{
  auto face = FontFace::load(nacar::test::textTestFontBytes(),
                             nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  return std::move(face).value();
}

struct HasTagSpec
{
  std::span<const std::byte> bytes;
  std::size_t record = 0;
  std::string_view tag;
};

bool hasTag(HasTagSpec spec)
{
  const auto [bytes, record, tag] = spec;
  return std::ranges::equal(bytes.subspan(record, 4), tag,
                            [](std::byte left, char right) {
                              return std::to_integer<char>(left) == right;
                            });
}

struct ReadBigEndianSpec
{
  std::span<const std::byte> bytes;
  std::size_t offset = 0;
  std::size_t length = 0;
};

std::size_t readBigEndian(ReadBigEndianSpec spec)
{
  const auto [bytes, offset, length] = spec;
  auto value = std::size_t{0};
  for (std::size_t index = 0; index < length; ++index) {
    value = value * 256 + std::to_integer<std::size_t>(bytes[offset + index]);
  }
  return value;
}

std::size_t findTable(std::span<const std::byte> bytes, std::string_view tag)
{
  const auto count = readBigEndian(
      ReadBigEndianSpec{.bytes = bytes, .offset = 4, .length = 2});
  for (std::size_t index = 0; index < count; ++index) {
    const auto record = 12 + 16 * index;
    if (hasTag(HasTagSpec{.bytes = bytes, .record = record, .tag = tag})) {
      return readBigEndian(
          ReadBigEndianSpec{.bytes = bytes, .offset = record + 8, .length = 4});
    }
  }
  return 0;
}

std::vector<std::byte> testFontWithCorruptGlyph(std::uint32_t glyphId)
{
  auto bytes = std::vector<std::byte>(nacar::test::textTestFontBytes().begin(),
                                      nacar::test::textTestFontBytes().end());
  const auto loca = findTable(bytes, "loca");
  const auto glyf = findTable(bytes, "glyf");
  const auto outline =
      glyf +
      2 * readBigEndian(
              ReadBigEndianSpec{.bytes = bytes,
                                .offset = loca +
                                          2 * static_cast<std::size_t>(glyphId),
                                .length = 2});
  bytes[outline] = std::byte{0x7F};
  bytes[outline + 1] = std::byte{0xFF};
  return bytes;
}

std::vector<std::uint8_t> packedRows(const FT_Bitmap& bitmap)
{
  auto bytes = std::vector<std::uint8_t>{};
  const auto width = static_cast<std::size_t>(bitmap.width);
  bytes.reserve(width * bitmap.rows);
  for (auto row = 0U; row < bitmap.rows; ++row) {
    const auto* from =
        bitmap.buffer + static_cast<std::ptrdiff_t>(row) * bitmap.pitch;
    bytes.insert(bytes.end(), from, from + width);
  }
  return bytes;
}

struct FtRenderSpec
{
  FT_Face face = nullptr;
  std::uint32_t glyphId = 0;
  double sizePx = 0.0;
};

FT_Error ftRender(FtRenderSpec spec)
{
  const auto [face, glyphId, sizePx] = spec;
  const auto scale = static_cast<FT_F26Dot6>(std::lround(sizePx * 64.0));
  const auto sized = FT_Set_Char_Size(face, scale, scale, 72, 72);
  if (sized != 0) {
    return sized;
  }
  const auto loaded = FT_Load_Glyph(face, glyphId, FT_LOAD_DEFAULT);
  if (loaded != 0) {
    return loaded;
  }
  return FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL);
}
}

TEST_CASE("rasterized glyph metrics match FreeType rendering the same glyph")
{
  auto reference = loadTestFace();
  auto face = loadTestFace();
  const auto raster = GENERATE(from_range(RASTER_CASES));
  INFO(raster.glyphId);
  INFO(raster.sizePx);
  const auto freeType = reference.freeTypeFace();
  REQUIRE(ftRender(FtRenderSpec{.face = freeType,
                                .glyphId = raster.glyphId,
                                .sizePx = raster.sizePx}) == 0);
  const auto& slot = *freeType->glyph;
  const auto bitmap = rasterize(RasterizeGlyphParams{.face = face,
                                                     .glyphId = raster.glyphId,
                                                     .sizePx = raster.sizePx});
  REQUIRE(bitmap.has_value());
  CHECK(bitmap.value().width == slot.bitmap.width);
  CHECK(bitmap.value().height == slot.bitmap.rows);
  CHECK(bitmap.value().bearingX == slot.bitmap_left);
  CHECK(bitmap.value().bearingY == slot.bitmap_top);
}

TEST_CASE("rasterized glyphs match the golden metrics and checksums")
{
  auto face = loadTestFace();
  const auto raster = GENERATE(from_range(RASTER_CASES));
  INFO(raster.glyphId);
  INFO(raster.sizePx);
  const auto bitmap = rasterize(RasterizeGlyphParams{.face = face,
                                                     .glyphId = raster.glyphId,
                                                     .sizePx = raster.sizePx});
  REQUIRE(bitmap.has_value());
  CHECK(bitmap.value().width == raster.width);
  CHECK(bitmap.value().height == raster.height);
  CHECK(bitmap.value().bearingX == raster.bearingX);
  CHECK(bitmap.value().bearingY == raster.bearingY);
  CHECK(bitmap.value().pitch == raster.width);
  CHECK(bitmap.value().bytes.size() ==
        static_cast<std::size_t>(raster.width) * raster.height);
  CHECK(fnv1a(bitmap.value().bytes) == raster.checksum);
}

TEST_CASE("the space glyph rasterizes to a zero-size bitmap")
{
  auto face = loadTestFace();
  const auto bitmap = rasterize(RasterizeGlyphParams{.face = face,
                                                     .glyphId = GLYPH_SPACE,
                                                     .sizePx = 16.0});
  REQUIRE(bitmap.has_value());
  CHECK(bitmap.value().width == 0);
  CHECK(bitmap.value().height == 0);
  CHECK(bitmap.value().pitch == 0);
  CHECK(bitmap.value().bytes.empty());
}

TEST_CASE("the glyph with id 0 rasterizes")
{
  auto face = loadTestFace();
  const auto bitmap = rasterize(
      RasterizeGlyphParams{.face = face, .glyphId = 0, .sizePx = 16.0});
  REQUIRE(bitmap.has_value());
}

TEST_CASE("a glyph id at or past the glyph count is an error")
{
  auto face = loadTestFace();
  const auto glyphId = GENERATE(std::uint32_t{428}, std::uint32_t{1000},
                                std::numeric_limits<std::uint32_t>::max());
  const auto bitmap = rasterize(
      RasterizeGlyphParams{.face = face, .glyphId = glyphId, .sizePx = 16.0});
  REQUIRE_FALSE(bitmap.has_value());
  CHECK(nacar::is(bitmap.error(), nacar::font_errors::UNKNOWN_GLYPH));
}

TEST_CASE(
    "rasterizing rejects a size that is not finite, not positive or too large")
{
  auto face = loadTestFace();
  const auto size =
      GENERATE(std::numeric_limits<double>::quiet_NaN(), 0.0, -4.0, 4096.5);
  const auto bitmap = rasterize(
      RasterizeGlyphParams{.face = face, .glyphId = GLYPH_A, .sizePx = size});
  REQUIRE_FALSE(bitmap.has_value());
  CHECK(nacar::is(bitmap.error(), nacar::font_errors::INVALID_SIZE));
}

TEST_CASE("a glyph whose outline data is corrupt is an error")
{
  const auto bytes = testFontWithCorruptGlyph(GLYPH_A);
  auto face = FontFace::load(bytes, nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  const auto bitmap = rasterize(RasterizeGlyphParams{.face = face.value(),
                                                     .glyphId = GLYPH_A,
                                                     .sizePx = 16.0});
  REQUIRE_FALSE(bitmap.has_value());
  CHECK(nacar::is(bitmap.error(), nacar::font_errors::RASTERIZE_FAILED));
}

TEST_CASE("a subpixel offset renders the outline shifted by that quarter pixel")
{
  auto face = loadTestFace();
  auto reference = loadTestFace();
  const auto subpixel =
      GENERATE(std::uint32_t{1}, std::uint32_t{2}, std::uint32_t{3});
  const auto glyph =
      GENERATE(GLYPH_A, GLYPH_V, GLYPH_E_ACUTE, GLYPH_ACUTE_COMB);
  INFO(subpixel);
  INFO(glyph);
  const auto bitmap = rasterize(RasterizeGlyphParams{.face = face,
                                                     .glyphId = glyph,
                                                     .sizePx = 16.0,
                                                     .subpixelX = subpixel});
  REQUIRE(bitmap.has_value());
  const auto freeType = reference.freeTypeFace();
  REQUIRE(FT_Set_Char_Size(freeType, FT_F26Dot6{16} * 64, FT_F26Dot6{16} * 64,
                           72, 72) == 0);
  REQUIRE(FT_Load_Glyph(freeType, glyph, FT_LOAD_DEFAULT | FT_LOAD_NO_BITMAP) ==
          0);
  FT_Outline_Translate(&freeType->glyph->outline,
                       static_cast<FT_Pos>(subpixel) * 16, 0);
  REQUIRE(FT_Render_Glyph(freeType->glyph, FT_RENDER_MODE_NORMAL) == 0);
  const auto& slot = *freeType->glyph;
  CHECK(bitmap.value().width == slot.bitmap.width);
  CHECK(bitmap.value().height == slot.bitmap.rows);
  CHECK(bitmap.value().bearingX == slot.bitmap_left);
  CHECK(bitmap.value().bearingY == slot.bitmap_top);
  CHECK(fnv1a(bitmap.value().bytes) == fnv1a(packedRows(slot.bitmap)));
}

TEST_CASE(
    "the four subpixel buckets of a diagonal glyph give four different bitmaps")
{
  auto face = loadTestFace();
  auto checksums = std::vector<std::uint64_t>{};
  for (auto subpixel = std::uint32_t{0}; subpixel < 4; ++subpixel) {
    const auto bitmap = rasterize(RasterizeGlyphParams{.face = face,
                                                       .glyphId = GLYPH_V,
                                                       .sizePx = 16.0,
                                                       .subpixelX = subpixel});
    REQUIRE(bitmap.has_value());
    checksums.push_back(fnv1a(bitmap.value().bytes));
  }
  for (auto left = std::size_t{0}; left < checksums.size(); ++left) {
    for (auto right = left + 1; right < checksums.size(); ++right) {
      CHECK(checksums[left] != checksums[right]);
    }
  }
}

TEST_CASE("a subpixel offset past three quarter pixels is an error")
{
  auto face = loadTestFace();
  const auto subpixel = GENERATE(std::uint32_t{4}, std::uint32_t{5},
                                 std::numeric_limits<std::uint32_t>::max());
  const auto bitmap = rasterize(RasterizeGlyphParams{.face = face,
                                                     .glyphId = GLYPH_A,
                                                     .sizePx = 16.0,
                                                     .subpixelX = subpixel});
  REQUIRE_FALSE(bitmap.has_value());
  CHECK(nacar::is(bitmap.error(), nacar::font_errors::INVALID_SUBPIXEL));
}
