#include "text-test-font.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/shape-run.hxx"

#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

using nacar::text::FontFace;
using nacar::text::OpenTypeFeature;
using nacar::text::ShapeRunParams;
using nacar::text::TextDirection;

namespace
{
struct ExpectedGlyph
{
  std::uint32_t glyphId;
  std::uint32_t cluster;
  std::int32_t xAdvance;
  std::int32_t xOffset;
};

struct GoldenCase
{
  std::string_view name;
  std::string_view text;
  TextDirection direction;
  std::string_view script;
  std::string_view language;
  double sizePx;
  std::span<const OpenTypeFeature> features;
  std::span<const ExpectedGlyph> glyphs;
};

constexpr auto KERN_OFF =
    std::array<OpenTypeFeature, 1>{OpenTypeFeature{.tag = "kern", .value = 0}};
constexpr auto LIGATURE_OFF =
    std::array<OpenTypeFeature, 1>{OpenTypeFeature{.tag = "liga", .value = 0}};

constexpr auto AV_16 = std::array<ExpectedGlyph, 2>{
    ExpectedGlyph{.glyphId = 34, .cluster = 0, .xAdvance = 636, .xOffset = 0},
    ExpectedGlyph{.glyphId = 55, .cluster = 1, .xAdvance = 701, .xOffset = 0}};
constexpr auto AV_16_KERN_OFF = std::array<ExpectedGlyph, 2>{
    ExpectedGlyph{.glyphId = 34, .cluster = 0, .xAdvance = 701, .xOffset = 0},
    ExpectedGlyph{.glyphId = 55, .cluster = 1, .xAdvance = 701, .xOffset = 0}};
constexpr auto FI_24 = std::array<ExpectedGlyph, 1>{
    ExpectedGlyph{.glyphId = 400, .cluster = 0, .xAdvance = 968, .xOffset = 0}};
constexpr auto FI_24_LIGATURE_OFF = std::array<ExpectedGlyph, 2>{
    ExpectedGlyph{.glyphId = 71, .cluster = 0, .xAdvance = 541, .xOffset = 0},
    ExpectedGlyph{.glyphId = 74, .cluster = 1, .xAdvance = 427, .xOffset = 0}};
constexpr auto TO_TA_24 = std::array<ExpectedGlyph, 5>{
    ExpectedGlyph{.glyphId = 53, .cluster = 0, .xAdvance = 677, .xOffset = 0},
    ExpectedGlyph{.glyphId = 80, .cluster = 1, .xAdvance = 940, .xOffset = 0},
    ExpectedGlyph{.glyphId = 1, .cluster = 2, .xAdvance = 488, .xOffset = 0},
    ExpectedGlyph{.glyphId = 53, .cluster = 3, .xAdvance = 684, .xOffset = 0},
    ExpectedGlyph{.glyphId = 66, .cluster = 4, .xAdvance = 941, .xOffset = 0}};
constexpr auto X_ACUTE_20 = std::array<ExpectedGlyph, 2>{
    ExpectedGlyph{.glyphId = 89, .cluster = 0, .xAdvance = 758, .xOffset = 0},
    ExpectedGlyph{.glyphId = 205, .cluster = 0, .xAdvance = 0, .xOffset = -57}};
constexpr auto E_ACUTE_16 = std::array<ExpectedGlyph, 1>{
    ExpectedGlyph{.glyphId = 169, .cluster = 0, .xAdvance = 630, .xOffset = 0}};
constexpr auto HEBREW_RTL_16 = std::array<ExpectedGlyph, 3>{
    ExpectedGlyph{.glyphId = 324, .cluster = 4, .xAdvance = 422, .xOffset = 0},
    ExpectedGlyph{.glyphId = 323, .cluster = 2, .xAdvance = 592, .xOffset = 0},
    ExpectedGlyph{.glyphId = 322, .cluster = 0, .xAdvance = 685, .xOffset = 0}};
constexpr auto A_SPACE_B_16 = std::array<ExpectedGlyph, 3>{
    ExpectedGlyph{.glyphId = 66, .cluster = 0, .xAdvance = 628, .xOffset = 0},
    ExpectedGlyph{.glyphId = 1, .cluster = 1, .xAdvance = 326, .xOffset = 0},
    ExpectedGlyph{.glyphId = 67, .cluster = 2, .xAdvance = 650, .xOffset = 0}};

constexpr auto GOLDEN_CASES = std::array<GoldenCase, 9>{
    GoldenCase{.name = "AV at 16 px",
               .text = "AV",
               .direction = TextDirection::ltr,
               .script = "Latn",
               .language = "en",
               .sizePx = 16.0,
               .features = {},
               .glyphs = AV_16},
    GoldenCase{.name = "AV at 16 px without kern",
               .text = "AV",
               .direction = TextDirection::ltr,
               .script = "Latn",
               .language = "en",
               .sizePx = 16.0,
               .features = KERN_OFF,
               .glyphs = AV_16_KERN_OFF},
    GoldenCase{.name = "fi at 24 px",
               .text = "fi",
               .direction = TextDirection::ltr,
               .script = "Latn",
               .language = "en",
               .sizePx = 24.0,
               .features = {},
               .glyphs = FI_24},
    GoldenCase{.name = "fi at 24 px without liga",
               .text = "fi",
               .direction = TextDirection::ltr,
               .script = "Latn",
               .language = "en",
               .sizePx = 24.0,
               .features = LIGATURE_OFF,
               .glyphs = FI_24_LIGATURE_OFF},
    GoldenCase{.name = "To Ta with a space at 24 px",
               .text = "To Ta",
               .direction = TextDirection::ltr,
               .script = "Latn",
               .language = "en",
               .sizePx = 24.0,
               .features = {},
               .glyphs = TO_TA_24},
    GoldenCase{.name = "a base with a combining acute at 20 px",
               .text = "x\xCC\x81",
               .direction = TextDirection::ltr,
               .script = "Latn",
               .language = "en",
               .sizePx = 20.0,
               .features = {},
               .glyphs = X_ACUTE_20},
    GoldenCase{.name = "precomposed e acute at 16 px",
               .text = "\xC3\xA9",
               .direction = TextDirection::ltr,
               .script = "Latn",
               .language = "en",
               .sizePx = 16.0,
               .features = {},
               .glyphs = E_ACUTE_16},
    GoldenCase{.name = "Hebrew right to left at 16 px",
               .text = "\xD7\x90\xD7\x91\xD7\x92",
               .direction = TextDirection::rtl,
               .script = "Hebr",
               .language = "he",
               .sizePx = 16.0,
               .features = {},
               .glyphs = HEBREW_RTL_16},
    GoldenCase{.name = "a space and b at 16 px",
               .text = "a b",
               .direction = TextDirection::ltr,
               .script = "Latn",
               .language = "en",
               .sizePx = 16.0,
               .features = {},
               .glyphs = A_SPACE_B_16},
};
}

TEST_CASE("shaping matches the golden results of HarfBuzz 15.0.0")
{
  auto loaded = FontFace::load(nacar::test::textTestFontBytes(),
                               nacar::text::fonts::FontFile{});
  REQUIRE(loaded.has_value());
  auto face = std::move(loaded).value();
  for (const auto& golden : GOLDEN_CASES) {
    INFO(golden.name);
    const auto params = ShapeRunParams{.face = face,
                                       .sizePx = golden.sizePx,
                                       .text = golden.text,
                                       .direction = golden.direction,
                                       .script = golden.script,
                                       .language = golden.language,
                                       .features = golden.features};
    const auto glyphs = nacar::text::shapeRun(params);
    REQUIRE(glyphs.has_value());
    REQUIRE(glyphs.value().size() == golden.glyphs.size());
    for (std::size_t index = 0; index < golden.glyphs.size(); ++index) {
      const auto& actual = glyphs.value()[index];
      const auto& expected = golden.glyphs[index];
      CHECK(actual.glyphId == expected.glyphId);
      CHECK(actual.cluster == expected.cluster);
      CHECK(actual.xAdvance == expected.xAdvance);
      CHECK(actual.xOffset == expected.xOffset);
      CHECK(actual.yAdvance == 0);
      CHECK(actual.yOffset == 0);
    }
  }
}
