#include "text-test-font.hxx"
#include "text/font-errors.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <freetype/freetype.h>
#include <freetype/ftimage.h>
#include <freetype/ftmm.h>
#include <freetype/ftoutln.h>
#include <freetype/fttypes.h>
#include <harfbuzz/hb-ot.h>
#include <harfbuzz/hb.h>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <utility>
#include <vector>

using nacar::is;
using nacar::text::FontFace;
using nacar::text::fonts::FontAxisValue;
using nacar::text::fonts::FontFile;
using nacar::text::fonts::Slant;

namespace
{
constexpr auto WGHT = std::uint32_t{0x77676874};
constexpr auto ITAL = std::uint32_t{0x6974616C};
constexpr auto SLNT = std::uint32_t{0x736C6E74};
constexpr auto OPSZ = std::uint32_t{0x6F70737A};
constexpr auto REGULAR_INSTANCE = std::uint16_t{1};
constexpr auto BOLD_INSTANCE = std::uint16_t{2};
constexpr auto BLACK_INSTANCE = std::uint16_t{3};
constexpr auto PROBE_CODE_POINTS =
    std::array<char32_t, 6>{U'A', U'W', U'g', U'k', U'o', U'1'};

FontFile instanceFile(std::uint16_t namedInstance)
{
  auto file = FontFile{};
  file.namedInstance = namedInstance;
  return file;
}

FontFile faceFile(std::uint32_t faceIndex)
{
  auto file = FontFile{};
  file.faceIndex = faceIndex;
  return file;
}

FontFile axisFile(std::uint32_t tag, float value)
{
  auto file = FontFile{};
  file.axisCount = 1;
  file.axes[0] = FontAxisValue{.tag = tag, .value = value};
  return file;
}

FontFile requestFile(std::uint16_t weight, Slant slant)
{
  auto file = FontFile{};
  file.requestedWeight = weight;
  file.requestedSlant = slant;
  return file;
}

FontFace loadVariable(const FontFile& file)
{
  auto face = FontFace::load(nacar::test::textVariableTestFontBytes(), file);
  REQUIRE(face.has_value());
  return std::move(face).value();
}

double designValue(const FontFace& face, std::uint32_t tag)
{
  auto* hbFace = hb_font_get_face(face.harfBuzzFont());
  const auto count = hb_ot_var_get_axis_count(hbFace);
  auto infos = std::vector<hb_ot_var_axis_info_t>(count);
  auto total = count;
  hb_ot_var_get_axis_infos(hbFace, 0, &total, infos.data());
  auto coordinates = std::vector<FT_Fixed>(count);
  REQUIRE(FT_Get_Var_Design_Coordinates(face.freeTypeFace(), count,
                                        coordinates.data()) == 0);
  const auto found =
      std::ranges::find_if(infos, [tag](const hb_ot_var_axis_info_t& info) {
        return info.tag == tag;
      });
  REQUIRE(found != infos.end());
  return static_cast<double>(coordinates[found->axis_index]) / 65536.0;
}

hb_codepoint_t glyphOf(const FontFace& face, char32_t codePoint)
{
  auto glyph = hb_codepoint_t{0};
  REQUIRE(hb_font_get_nominal_glyph(face.harfBuzzFont(),
                                    static_cast<hb_codepoint_t>(codePoint),
                                    &glyph) != 0);
  REQUIRE(glyph != 0);
  return glyph;
}

std::int32_t harfBuzzAdvance(const FontFace& face, hb_codepoint_t glyph)
{
  return hb_font_get_glyph_h_advance(face.harfBuzzFont(), glyph);
}

std::int32_t freeTypeAdvance(FontFace& face, hb_codepoint_t glyph)
{
  auto* freeType = face.freeTypeFace();
  REQUIRE(FT_Set_Pixel_Sizes(freeType, 0, face.metrics().unitsPerEm) == 0);
  REQUIRE(FT_Load_Glyph(freeType, glyph, FT_LOAD_NO_HINTING) == 0);
  return static_cast<std::int32_t>(freeType->glyph->metrics.horiAdvance / 64);
}

FT_BBox freeTypeBox(FontFace& face, hb_codepoint_t glyph)
{
  auto* freeType = face.freeTypeFace();
  REQUIRE(FT_Set_Pixel_Sizes(freeType, 0, face.metrics().unitsPerEm) == 0);
  REQUIRE(FT_Load_Glyph(freeType, glyph,
                        FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP) == 0);
  auto box = FT_BBox{};
  FT_Outline_Get_CBox(&freeType->glyph->outline, &box);
  return box;
}

void requireSameAdvances(FontFace& actual, FontFace& expected)
{
  for (const auto codePoint : PROBE_CODE_POINTS) {
    CAPTURE(static_cast<std::uint32_t>(codePoint));
    const auto actualGlyph = glyphOf(actual, codePoint);
    const auto expectedGlyph = glyphOf(expected, codePoint);
    CHECK(harfBuzzAdvance(actual, actualGlyph) ==
          harfBuzzAdvance(expected, expectedGlyph));
    CHECK(freeTypeAdvance(actual, actualGlyph) ==
          freeTypeAdvance(expected, expectedGlyph));
  }
}

void requireEnginesAgree(FontFace& face)
{
  for (const auto codePoint : PROBE_CODE_POINTS) {
    CAPTURE(static_cast<std::uint32_t>(codePoint));
    const auto glyph = glyphOf(face, codePoint);
    CHECK(harfBuzzAdvance(face, glyph) == freeTypeAdvance(face, glyph));
  }
}
}

TEST_CASE("the default instance of the variable font has the regular advances")
{
  auto defaults = loadVariable(FontFile{});
  auto regular = loadVariable(instanceFile(REGULAR_INSTANCE));
  requireSameAdvances(defaults, regular);
}

TEST_CASE("the HarfBuzz advance of each glyph equals the FreeType advance in "
          "every named instance")
{
  const auto instance = GENERATE(std::uint16_t{0}, REGULAR_INSTANCE,
                                 BOLD_INSTANCE, BLACK_INSTANCE);
  CAPTURE(instance);
  auto face = loadVariable(instanceFile(instance));
  requireEnginesAgree(face);
}

TEST_CASE("a bold named instance has advances that differ from the regular one")
{
  auto regular = loadVariable(instanceFile(REGULAR_INSTANCE));
  auto bold = loadVariable(instanceFile(BOLD_INSTANCE));
  const auto glyph = glyphOf(regular, U'A');
  CHECK(harfBuzzAdvance(bold, glyph) != harfBuzzAdvance(regular, glyph));
  CHECK(freeTypeAdvance(bold, glyph) != freeTypeAdvance(regular, glyph));
}

TEST_CASE("the outline of a glyph changes with the named instance")
{
  auto regular = loadVariable(instanceFile(REGULAR_INSTANCE));
  auto black = loadVariable(instanceFile(BLACK_INSTANCE));
  const auto glyph = glyphOf(regular, U'o');
  const auto regularBox = freeTypeBox(regular, glyph);
  const auto blackBox = freeTypeBox(black, glyph);
  CHECK(blackBox.xMax - blackBox.xMin > regularBox.xMax - regularBox.xMin);
}

TEST_CASE("an axis value equal to a named instance gives that instance's "
          "advances")
{
  auto bold = loadVariable(instanceFile(BOLD_INSTANCE));
  auto byAxis = loadVariable(axisFile(WGHT, 700.0F));
  requireSameAdvances(byAxis, bold);
  requireEnginesAgree(byAxis);
}

TEST_CASE("an axis value outside the axis range is clamped to the range")
{
  const auto value = GENERATE(2000.0F, 1.0e30F);
  auto clamped = loadVariable(axisFile(WGHT, value));
  auto black = loadVariable(instanceFile(BLACK_INSTANCE));
  requireSameAdvances(clamped, black);
  requireEnginesAgree(clamped);
}

TEST_CASE("an axis value below the axis range is clamped to the minimum")
{
  auto clamped = loadVariable(axisFile(WGHT, -100.0F));
  auto regular = loadVariable(instanceFile(REGULAR_INSTANCE));
  requireSameAdvances(clamped, regular);
}

TEST_CASE("a named instance past the last instance is an error")
{
  const auto instance = GENERATE(std::uint16_t{4}, std::uint16_t{0xFFFF});
  const auto face = FontFace::load(nacar::test::textVariableTestFontBytes(),
                                   instanceFile(instance));
  REQUIRE_FALSE(face.has_value());
  CHECK(is(face.error(), nacar::font_errors::NAMED_INSTANCE_OUT_OF_RANGE));
}

TEST_CASE("a named instance of a font without variations is an error")
{
  const auto face = FontFace::load(nacar::test::textTestFontBytes(),
                                   instanceFile(REGULAR_INSTANCE));
  REQUIRE_FALSE(face.has_value());
  CHECK(is(face.error(), nacar::font_errors::NAMED_INSTANCE_OUT_OF_RANGE));
}

TEST_CASE("an axis tag the font does not declare is an error")
{
  const auto face = FontFace::load(nacar::test::textVariableTestFontBytes(),
                                   axisFile(OPSZ, 0.0F));
  REQUIRE_FALSE(face.has_value());
  CHECK(is(face.error(), nacar::font_errors::UNKNOWN_AXIS));
}

TEST_CASE("an axis value on a font without variations is an error")
{
  const auto face =
      FontFace::load(nacar::test::textTestFontBytes(), axisFile(WGHT, 700.0F));
  REQUIRE_FALSE(face.has_value());
  CHECK(is(face.error(), nacar::font_errors::UNKNOWN_AXIS));
}

TEST_CASE("the same axis listed twice is an error")
{
  auto file = FontFile{};
  file.axisCount = 2;
  file.axes[0] = FontAxisValue{.tag = WGHT, .value = 500.0F};
  file.axes[1] = FontAxisValue{.tag = WGHT, .value = 600.0F};
  const auto face =
      FontFace::load(nacar::test::textVariableTestFontBytes(), file);
  REQUIRE_FALSE(face.has_value());
  CHECK(is(face.error(), nacar::font_errors::DUPLICATE_AXIS));
}

TEST_CASE("an axis value that is not a finite number is an error")
{
  const auto value = GENERATE(std::numeric_limits<float>::quiet_NaN(),
                              std::numeric_limits<float>::infinity(),
                              -std::numeric_limits<float>::infinity());
  const auto face = FontFace::load(nacar::test::textVariableTestFontBytes(),
                                   axisFile(WGHT, value));
  REQUIRE_FALSE(face.has_value());
  CHECK(is(face.error(), nacar::font_errors::INVALID_AXIS_VALUE));
}

TEST_CASE("more axis values than the bound are an error")
{
  auto file = FontFile{};
  file.axisCount =
      static_cast<std::uint8_t>(nacar::text::fonts::MAX_FONT_AXES + 1);
  const auto face =
      FontFace::load(nacar::test::textVariableTestFontBytes(), file);
  REQUIRE_FALSE(face.has_value());
  CHECK(is(face.error(), nacar::font_errors::TOO_MANY_AXES));
}

TEST_CASE("a face index with bits above the low 16 is an error")
{
  const auto face = FontFace::load(nacar::test::textVariableTestFontBytes(),
                                   faceFile(0x10000));
  REQUIRE_FALSE(face.has_value());
  CHECK(is(face.error(), nacar::font_errors::FACE_INDEX_OUT_OF_RANGE));
}

TEST_CASE("a requested weight sets the wght axis when no axis value is given")
{
  const auto face = loadVariable(requestFile(700, Slant::upright));
  CHECK(designValue(face, WGHT) == 700.0);
  auto bold = loadVariable(instanceFile(BOLD_INSTANCE));
  auto requested = loadVariable(requestFile(700, Slant::upright));
  requireSameAdvances(requested, bold);
}

TEST_CASE("a requested weight beyond the axis maximum is clamped to it")
{
  const auto weight = GENERATE(std::uint16_t{950}, std::uint16_t{1000});
  CAPTURE(weight);
  const auto face = loadVariable(requestFile(weight, Slant::upright));
  CHECK(designValue(face, WGHT) == 900.0);
}

TEST_CASE("a requested weight below the axis minimum is clamped to it")
{
  const auto weight = GENERATE(std::uint16_t{1}, std::uint16_t{100});
  CAPTURE(weight);
  const auto face = loadVariable(requestFile(weight, Slant::upright));
  CHECK(designValue(face, WGHT) == 400.0);
}

TEST_CASE("an italic request sets the ital axis to one")
{
  const auto face = loadVariable(requestFile(400, Slant::italic));
  CHECK(designValue(face, ITAL) == 1.0);
  CHECK(designValue(face, SLNT) == 0.0);
}

TEST_CASE("an oblique request sets the slnt axis to the CSS default angle")
{
  const auto face = loadVariable(requestFile(400, Slant::oblique));
  CHECK(designValue(face, SLNT) == -14.0);
  CHECK(designValue(face, ITAL) == 0.0);
}

TEST_CASE("an upright request leaves the ital and slnt axes at their defaults")
{
  const auto face = loadVariable(requestFile(400, Slant::upright));
  CHECK(designValue(face, ITAL) == 0.0);
  CHECK(designValue(face, SLNT) == 0.0);
}

TEST_CASE("an explicit axis value from the backend is not overridden by the "
          "request")
{
  auto file = requestFile(700, Slant::upright);
  file.axisCount = 1;
  file.axes[0] = FontAxisValue{.tag = WGHT, .value = 500.0F};
  const auto face = loadVariable(file);
  CHECK(designValue(face, WGHT) == 500.0);
}

TEST_CASE("a named instance is not overridden by the request")
{
  auto file = requestFile(950, Slant::italic);
  file.namedInstance = BOLD_INSTANCE;
  const auto face = loadVariable(file);
  CHECK(designValue(face, WGHT) == 700.0);
  CHECK(designValue(face, ITAL) == 0.0);
}

TEST_CASE("a request on a font without variations changes nothing")
{
  const auto face = FontFace::load(nacar::test::textTestFontBytes(),
                                   requestFile(700, Slant::italic));
  REQUIRE(face.has_value());
}
