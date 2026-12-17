#include "text-test-font.hxx"
#include "text/font-errors.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/shape-run.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

using nacar::text::FontFace;
using nacar::text::OpenTypeFeature;
using nacar::text::ShapeRunParams;
using nacar::text::TextDirection;

namespace
{
constexpr std::uint32_t GLYPH_A = 34;
constexpr std::uint32_t GLYPH_V = 55;
constexpr std::uint32_t GLYPH_LIGATURE_FI = 400;
constexpr std::uint32_t GLYPH_F = 71;
constexpr std::uint32_t GLYPH_I = 74;
constexpr std::uint32_t GLYPH_ACUTE_COMB = 205;
constexpr std::uint32_t GLYPH_X = 89;
constexpr std::uint32_t GLYPH_ALEF = 322;
constexpr std::uint32_t GLYPH_BET = 323;
constexpr std::uint32_t GLYPH_GIMEL = 324;

constexpr auto NO_FEATURES = std::span<const OpenTypeFeature>{};

FontFace loadTestFace()
{
  auto face = FontFace::load(nacar::test::textTestFontBytes(),
                             nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  return std::move(face).value();
}

ShapeRunParams latinParams(FontFace& face, std::string_view text)
{
  return ShapeRunParams{.face = face,
                        .sizePx = 16.0,
                        .text = text,
                        .direction = TextDirection::ltr,
                        .script = "Latn",
                        .language = "en",
                        .features = NO_FEATURES};
}
}

TEST_CASE("shaping an empty text gives no glyphs")
{
  auto face = loadTestFace();
  const auto glyphs = nacar::text::shapeRun(latinParams(face, ""));
  REQUIRE(glyphs.has_value());
  CHECK(glyphs.value().empty());
}

TEST_CASE("each plain Latin character shapes to one glyph with its byte offset")
{
  auto face = loadTestFace();
  const auto glyphs = nacar::text::shapeRun(latinParams(face, "AV"));
  REQUIRE(glyphs.has_value());
  REQUIRE(glyphs.value().size() == 2);
  CHECK(glyphs.value()[0].glyphId == GLYPH_A);
  CHECK(glyphs.value()[0].cluster == 0);
  CHECK(glyphs.value()[1].glyphId == GLYPH_V);
  CHECK(glyphs.value()[1].cluster == 1);
}

TEST_CASE("the kerning pair AV is applied by default and removed by a feature")
{
  auto face = loadTestFace();
  const auto kerned = nacar::text::shapeRun(latinParams(face, "AV"));
  REQUIRE(kerned.has_value());
  REQUIRE(kerned.value().size() == 2);
  CHECK(kerned.value()[0].xAdvance == 636);

  const auto off = OpenTypeFeature{.tag = "kern", .value = 0};
  auto params = latinParams(face, "AV");
  params.features = std::span<const OpenTypeFeature>(&off, 1);
  const auto unkerned = nacar::text::shapeRun(params);
  REQUIRE(unkerned.has_value());
  REQUIRE(unkerned.value().size() == 2);
  CHECK(unkerned.value()[0].xAdvance == 701);
}

TEST_CASE("the fi ligature forms one glyph that starts at the first byte")
{
  auto face = loadTestFace();
  const auto glyphs = nacar::text::shapeRun(latinParams(face, "fi"));
  REQUIRE(glyphs.has_value());
  REQUIRE(glyphs.value().size() == 1);
  CHECK(glyphs.value()[0].glyphId == GLYPH_LIGATURE_FI);
  CHECK(glyphs.value()[0].cluster == 0);
}

TEST_CASE("a feature disables the fi ligature and shapes two glyphs")
{
  auto face = loadTestFace();
  const auto off = OpenTypeFeature{.tag = "liga", .value = 0};
  auto params = latinParams(face, "fi");
  params.features = std::span<const OpenTypeFeature>(&off, 1);
  const auto glyphs = nacar::text::shapeRun(params);
  REQUIRE(glyphs.has_value());
  REQUIRE(glyphs.value().size() == 2);
  CHECK(glyphs.value()[0].glyphId == GLYPH_F);
  CHECK(glyphs.value()[1].glyphId == GLYPH_I);
}

TEST_CASE("a combining mark after its base is positioned over it")
{
  auto face = loadTestFace();
  const auto text = std::string_view{"x\xCC\x81"};
  const auto glyphs = nacar::text::shapeRun(latinParams(face, text));
  REQUIRE(glyphs.has_value());
  REQUIRE(glyphs.value().size() == 2);
  CHECK(glyphs.value()[0].glyphId == GLYPH_X);
  CHECK(glyphs.value()[1].glyphId == GLYPH_ACUTE_COMB);
  CHECK(glyphs.value()[0].cluster == 0);
  CHECK(glyphs.value()[1].cluster == 0);
  CHECK(glyphs.value()[1].xOffset < 0);
  CHECK(glyphs.value()[1].xAdvance == 0);
}

TEST_CASE(
    "right-to-left text lists its glyphs in visual order with byte clusters")
{
  auto face = loadTestFace();
  auto params = latinParams(face, "\xD7\x90\xD7\x91\xD7\x92");
  params.direction = TextDirection::rtl;
  params.script = "Hebr";
  params.language = "he";
  const auto glyphs = nacar::text::shapeRun(params);
  REQUIRE(glyphs.has_value());
  REQUIRE(glyphs.value().size() == 3);
  CHECK(glyphs.value()[0].glyphId == GLYPH_GIMEL);
  CHECK(glyphs.value()[0].cluster == 4);
  CHECK(glyphs.value()[1].glyphId == GLYPH_BET);
  CHECK(glyphs.value()[1].cluster == 2);
  CHECK(glyphs.value()[2].glyphId == GLYPH_ALEF);
  CHECK(glyphs.value()[2].cluster == 0);
}

TEST_CASE("an empty language tag means no language")
{
  auto face = loadTestFace();
  auto params = latinParams(face, "AV");
  params.language = "";
  const auto glyphs = nacar::text::shapeRun(params);
  REQUIRE(glyphs.has_value());
  CHECK(glyphs.value().size() == 2);
}

TEST_CASE("text that is not valid UTF-8 is an error")
{
  auto face = loadTestFace();
  const auto text = GENERATE(std::string_view{"\xC3"}, std::string_view{"\xFF"},
                             std::string_view{"A\x80"});
  const auto glyphs = nacar::text::shapeRun(latinParams(face, text));
  REQUIRE_FALSE(glyphs.has_value());
  CHECK(nacar::is(glyphs.error(), nacar::text_errors::INVALID_UTF8));
}

TEST_CASE(
    "shaping rejects a size that is not finite, not positive or too large")
{
  auto face = loadTestFace();
  const auto size = GENERATE(std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::infinity(), 0.0,
                             -16.0, 1.0 / 128.0, 4096.5);
  auto params = latinParams(face, "A");
  params.sizePx = size;
  const auto glyphs = nacar::text::shapeRun(params);
  REQUIRE_FALSE(glyphs.has_value());
  CHECK(nacar::is(glyphs.error(), nacar::font_errors::INVALID_SIZE));
}

TEST_CASE("a script tag that is not four letters in title case is an error")
{
  auto face = loadTestFace();
  const auto script =
      GENERATE(std::string_view{""}, std::string_view{"latn"},
               std::string_view{"LATN"}, std::string_view{"Lat"},
               std::string_view{"Latin"}, std::string_view{"L4tn"},
               std::string_view{"Latn "});
  auto params = latinParams(face, "A");
  params.script = script;
  const auto glyphs = nacar::text::shapeRun(params);
  REQUIRE_FALSE(glyphs.has_value());
  CHECK(nacar::is(glyphs.error(), nacar::font_errors::INVALID_SCRIPT));
}

TEST_CASE("a language tag with an empty, long or foreign subtag is an error")
{
  auto face = loadTestFace();
  const auto language =
      GENERATE(std::string_view{"en-"}, std::string_view{"-en"},
               std::string_view{"en--US"}, std::string_view{"en US"},
               std::string_view{"en_US"}, std::string_view{"e\xC3\xA9"},
               std::string_view{"abcdefghi"}, std::string_view{"en-abcdefghi"});
  auto params = latinParams(face, "A");
  params.language = language;
  const auto glyphs = nacar::text::shapeRun(params);
  REQUIRE_FALSE(glyphs.has_value());
  CHECK(nacar::is(glyphs.error(), nacar::font_errors::INVALID_LANGUAGE));
}

TEST_CASE("valid BCP 47 language tags are accepted")
{
  auto face = loadTestFace();
  const auto language =
      GENERATE(std::string_view{"en"}, std::string_view{"en-US"},
               std::string_view{"zh-Hant-TW"}, std::string_view{"x-private1"});
  auto params = latinParams(face, "A");
  params.language = language;
  CHECK(nacar::text::shapeRun(params).has_value());
}

TEST_CASE(
    "a feature tag that is not four printable ASCII characters is an error")
{
  auto face = loadTestFace();
  const auto tag =
      GENERATE(std::string_view{"kern"}.substr(0, 3), std::string_view{"kerns"},
               std::string_view{""}, std::string_view{"ke\x7Fn"},
               std::string_view{"ke\x01n"});
  const auto bad = OpenTypeFeature{.tag = tag, .value = 1};
  auto params = latinParams(face, "A");
  params.features = std::span<const OpenTypeFeature>(&bad, 1);
  const auto glyphs = nacar::text::shapeRun(params);
  REQUIRE_FALSE(glyphs.has_value());
  CHECK(nacar::is(glyphs.error(), nacar::font_errors::INVALID_FEATURE));
}

TEST_CASE("text longer than 2147483647 bytes is rejected before it is read")
{
  auto face = loadTestFace();
  const auto byte = std::array<char, 1>{'A'};
  const auto oversized =
      std::string_view(std::data(byte),
                       static_cast<std::size_t>(
                           std::numeric_limits<std::int32_t>::max()) +
                           1);
  const auto glyphs = nacar::text::shapeRun(latinParams(face, oversized));
  REQUIRE_FALSE(glyphs.has_value());
  CHECK(nacar::is(glyphs.error(), nacar::font_errors::TEXT_TOO_LONG));
}

namespace
{
bool sameGlyph(const nacar::text::ShapedGlyph& left,
               const nacar::text::ShapedGlyph& right)
{
  return left.glyphId == right.glyphId && left.cluster == right.cluster &&
         left.xAdvance == right.xAdvance && left.yAdvance == right.yAdvance &&
         left.xOffset == right.xOffset && left.yOffset == right.yOffset;
}
}

TEST_CASE("shapeRunInto gives the same glyphs as shapeRun")
{
  auto face = loadTestFace();
  const auto params = latinParams(face, "AV fi");
  const auto expected = nacar::text::shapeRun(params);
  REQUIRE(expected.has_value());

  auto scratch = nacar::text::ShapeScratch{};
  auto glyphs = std::vector<nacar::text::ShapedGlyph>{};
  const auto shaped =
      nacar::text::shapeRunInto(params,
                                nacar::text::ShapeRunOutput{.scratch = scratch,
                                                            .glyphs = glyphs});
  REQUIRE(shaped.has_value());
  REQUIRE(glyphs.size() == expected->size());
  for (auto index = std::size_t{0}; index < glyphs.size(); ++index) {
    CHECK(sameGlyph(glyphs[index], (*expected)[index]));
  }
}

TEST_CASE("shapeRunInto keeps the glyph vector's storage for a shorter run")
{
  auto face = loadTestFace();
  auto scratch = nacar::text::ShapeScratch{};
  auto glyphs = std::vector<nacar::text::ShapedGlyph>{};
  const auto output =
      nacar::text::ShapeRunOutput{.scratch = scratch, .glyphs = glyphs};
  REQUIRE(nacar::text::shapeRunInto(latinParams(face, "AVAVAVAV"), output)
              .has_value());
  const auto* storage = glyphs.data();
  const auto capacity = glyphs.capacity();

  const auto expected = nacar::text::shapeRun(latinParams(face, "AV"));
  REQUIRE(expected.has_value());
  REQUIRE(
      nacar::text::shapeRunInto(latinParams(face, "AV"), output).has_value());
  CHECK(glyphs.size() == expected->size());
  CHECK(glyphs.data() == storage);
  CHECK(glyphs.capacity() == capacity);
}

TEST_CASE("a rejected run leaves no glyphs in the output vector")
{
  auto face = loadTestFace();
  auto scratch = nacar::text::ShapeScratch{};
  auto glyphs = std::vector<nacar::text::ShapedGlyph>{};
  const auto output =
      nacar::text::ShapeRunOutput{.scratch = scratch, .glyphs = glyphs};
  REQUIRE(
      nacar::text::shapeRunInto(latinParams(face, "AV"), output).has_value());
  REQUIRE_FALSE(glyphs.empty());

  auto params = latinParams(face, "AV");
  params.script = "latn";
  const auto rejected = nacar::text::shapeRunInto(params, output);
  REQUIRE_FALSE(rejected.has_value());
  CHECK(nacar::is(rejected.error(), nacar::font_errors::INVALID_SCRIPT));
  CHECK(glyphs.empty());
}

TEST_CASE("an empty run through shapeRunInto clears the output")
{
  auto face = loadTestFace();
  auto scratch = nacar::text::ShapeScratch{};
  auto glyphs = std::vector<nacar::text::ShapedGlyph>{};
  const auto output =
      nacar::text::ShapeRunOutput{.scratch = scratch, .glyphs = glyphs};
  REQUIRE(
      nacar::text::shapeRunInto(latinParams(face, "AV"), output).has_value());
  REQUIRE(nacar::text::shapeRunInto(latinParams(face, ""), output).has_value());
  CHECK(glyphs.empty());
}
