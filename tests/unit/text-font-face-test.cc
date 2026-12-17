#include "text-test-font.hxx"
#include "text/font-errors.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <span>
#include <type_traits>
#include <utility>

using nacar::text::FontFace;
using nacar::text::fonts::FontFile;

namespace
{
constexpr auto NOT_A_FONT_BYTES = std::to_array<std::byte>(
    {std::byte{'n'}, std::byte{'o'}, std::byte{'t'}, std::byte{' '},
     std::byte{'a'}, std::byte{' '}, std::byte{'f'}, std::byte{'o'},
     std::byte{'n'}, std::byte{'t'}, std::byte{'.'}, std::byte{'.'},
     std::byte{'.'}, std::byte{'.'}, std::byte{'.'}, std::byte{'.'}});

constexpr auto NO_TABLES_BYTES = std::to_array<std::byte>(
    {std::byte{0x00}, std::byte{0x01}, std::byte{0x00}, std::byte{0x00},
     std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
     std::byte{0x00}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00}});

FontFace loadTestFace()
{
  auto face = FontFace::load(nacar::test::textTestFontBytes(), FontFile{});
  REQUIRE(face.has_value());
  return std::move(face).value();
}
}

TEST_CASE("a font loads from the bytes of a TrueType file")
{
  const auto face =
      FontFace::load(nacar::test::textTestFontBytes(), FontFile{});
  CHECK(face.has_value());
}

TEST_CASE("metrics of the test font match its font tables")
{
  auto face = loadTestFace();
  const auto metrics = face.metrics();
  CHECK(metrics.unitsPerEm == 2048);
  CHECK(metrics.ascender == 1901);
  CHECK(metrics.descender == -483);
  CHECK(metrics.lineGap == 0);
  CHECK(metrics.glyphCount == 428);
}

TEST_CASE("an empty byte span is not a font")
{
  const auto face = FontFace::load(std::span<const std::byte>{}, FontFile{});
  REQUIRE_FALSE(face.has_value());
  CHECK(nacar::is(face.error(), nacar::font_errors::EMPTY_DATA));
}

TEST_CASE("bytes that are not a font are an error")
{
  const auto face = FontFace::load(NOT_A_FONT_BYTES, FontFile{});
  REQUIRE_FALSE(face.has_value());
  CHECK(nacar::is(face.error(), nacar::font_errors::NOT_A_FONT));
}

TEST_CASE("a font cut short of its tables is an error")
{
  const auto bytes = nacar::test::textTestFontBytes();
  const auto face = FontFace::load(bytes.first(64), FontFile{});
  REQUIRE_FALSE(face.has_value());
  CHECK(nacar::is(face.error(), nacar::font_errors::NOT_A_FONT));
}

TEST_CASE("an sfnt header that lists no tables is not a font")
{
  const auto face = FontFace::load(NO_TABLES_BYTES, FontFile{});
  REQUIRE_FALSE(face.has_value());
  CHECK(nacar::is(face.error(), nacar::font_errors::NOT_A_FONT));
}

TEST_CASE("a face index past the last face is an error")
{
  const auto index = GENERATE(1U, 2U, 0xFFFFFFFFU);
  auto file = FontFile{};
  file.faceIndex = index;
  const auto face = FontFace::load(nacar::test::textTestFontBytes(), file);
  REQUIRE_FALSE(face.has_value());
  CHECK(nacar::is(face.error(), nacar::font_errors::FACE_INDEX_OUT_OF_RANGE));
}

TEST_CASE("font data above 2147483647 bytes is rejected before it is read")
{
  const auto bytes = nacar::test::textTestFontBytes();
  const auto oversized =
      std::span<const std::byte>(bytes.data(),
                                 static_cast<std::size_t>(
                                     std::numeric_limits<std::int32_t>::max()) +
                                     1);
  const auto face = FontFace::load(oversized, FontFile{});
  REQUIRE_FALSE(face.has_value());
  CHECK(nacar::is(face.error(), nacar::font_errors::DATA_TOO_LARGE));
}

TEST_CASE("a font face is move-only")
{
  STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<FontFace>);
  STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<FontFace>);
  STATIC_REQUIRE(std::is_move_constructible_v<FontFace>);
  STATIC_REQUIRE(std::is_move_assignable_v<FontFace>);
}

TEST_CASE("a moved font face keeps its metrics")
{
  auto original = loadTestFace();
  const auto moved = std::move(original);
  CHECK(moved.metrics().glyphCount == 428);
}

TEST_CASE("a font face assigned over another one releases the old face")
{
  auto target = loadTestFace();
  auto source = loadTestFace();
  target = std::move(source);
  CHECK(target.metrics().unitsPerEm == 2048);
  CHECK(target.metrics().glyphCount == 428);
}

TEST_CASE("a pixel size converts to 26.6 units")
{
  const auto size = GENERATE(std::pair{16.0, 1024}, std::pair{1.0 / 64.0, 1},
                             std::pair{0.5, 32}, std::pair{24.0, 1536},
                             std::pair{4096.0, 262144});
  const auto scale = nacar::text::fontScaleFromPixels(size.first);
  REQUIRE(scale.has_value());
  CHECK(scale.value() == size.second);
}

TEST_CASE(
    "a pixel size that is not finite, not positive or too large is rejected")
{
  const auto size = GENERATE(std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::infinity(),
                             -std::numeric_limits<double>::infinity(), 0.0,
                             -1.0, 1.0 / 128.0, 4096.0001, 1.0e300);
  const auto scale = nacar::text::fontScaleFromPixels(size);
  REQUIRE_FALSE(scale.has_value());
  CHECK(nacar::is(scale.error(), nacar::font_errors::INVALID_SIZE));
}
