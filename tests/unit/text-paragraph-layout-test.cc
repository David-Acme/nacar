#include "paragraph-test-data.hxx"
#include "text/font-errors.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/paragraph/paragraph-errors.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-query.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <utility>

using nacar::text::FontFace;
using nacar::text::ParagraphAlignment;
using nacar::text::ParagraphDirection;
using nacar::text::ParagraphLayout;
using nacar::text::ParagraphParams;

namespace
{
constexpr double SIZE_PX = 16.0;
constexpr double WIDE_PX = 10000.0;
constexpr std::string_view ALEF_BET = "\u05D0\u05D1";

FontFace loadFace()
{
  auto face = FontFace::load(nacar::test::paragraphTestFontBytes(),
                             nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  return std::move(face).value();
}

struct ParagraphOfSpec
{
  FontFace& face;
  std::string_view text;
  double widthPx = 0.0;
  ParagraphDirection direction = ParagraphDirection::automatic;
  ParagraphAlignment alignment = ParagraphAlignment::start;
};

ParagraphParams paragraphOf(ParagraphOfSpec spec)
{
  const auto [face, text, widthPx, direction, alignment] = spec;
  return ParagraphParams{.face = face,
                         .sizePx = SIZE_PX,
                         .text = text,
                         .widthPx = widthPx,
                         .direction = direction,
                         .alignment = alignment};
}

struct LayoutOfSpec
{
  FontFace& face;
  std::string_view text;
  double widthPx = 0.0;
  ParagraphDirection direction = ParagraphDirection::automatic;
  ParagraphAlignment alignment = ParagraphAlignment::start;
};

ParagraphLayout layoutOf(LayoutOfSpec spec)
{
  const auto [face, text, widthPx, direction, alignment] = spec;
  auto layout = ParagraphLayout{};
  const auto result =
      nacar::text::layoutParagraph(paragraphOf(
                                       ParagraphOfSpec{.face = face,
                                                       .text = text,
                                                       .widthPx = widthPx,
                                                       .direction = direction,
                                                       .alignment = alignment}),
                                   layout);
  REQUIRE(result.has_value());
  return layout;
}

std::int32_t widthOf(FontFace& face, std::string_view text)
{
  return layoutOf(LayoutOfSpec{.face = face,
                               .text = text,
                               .widthPx = WIDE_PX,
                               .direction = ParagraphDirection::automatic,
                               .alignment = ParagraphAlignment::start})
      .width();
}
}

TEST_CASE("an empty paragraph has one empty line and no glyphs")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "",
                            .widthPx = 100.0,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  REQUIRE(layout.lines().size() == 1);
  CHECK(layout.lines()[0].textBegin == 0);
  CHECK(layout.lines()[0].textEnd == 0);
  CHECK(layout.glyphs().empty());
  CHECK(layout.cells().empty());
  CHECK(layout.width() == 0);
  CHECK(layout.height() == layout.lineHeight());
}

TEST_CASE("the line height is the ascent, descent and line gap of the face")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "abc",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  const auto metrics = face.metrics();
  const auto scale = nacar::text::fontScaleFromPixels(SIZE_PX).value();
  const auto unitsPerEm = static_cast<double>(metrics.unitsPerEm);
  CHECK(layout.ascent() == std::lround(metrics.ascender * scale / unitsPerEm));
  CHECK(layout.descent() ==
        std::lround(-metrics.descender * scale / unitsPerEm));
  CHECK(layout.lineHeight() ==
        layout.ascent() + layout.descent() +
            std::lround(metrics.lineGap * scale / unitsPerEm));
  CHECK(layout.lineHeight() > 0);
}

TEST_CASE("the paragraph height is the line count times the line height")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "alpha beta gamma delta",
                            .widthPx = 60.0,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  REQUIRE(layout.lines().size() >= 2);
  CHECK(layout.height() ==
        static_cast<std::int32_t>(layout.lines().size()) * layout.lineHeight());
  CHECK(layout.lines()[1].top == layout.lineHeight());
}

TEST_CASE("a paragraph of spaces has no content width and no visible advance")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "   ",
                            .widthPx = 100.0,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  REQUIRE(layout.lines().size() == 1);
  CHECK(layout.lines()[0].contentWidth == 0);
  CHECK(layout.width() == 0);
  for (const auto& glyph : layout.glyphs()) {
    CHECK(glyph.advance == 0);
  }
}

TEST_CASE("trailing spaces hang outside the line width")
{
  auto face = loadFace();
  const auto alpha = widthOf(face, "alpha");
  const auto widthPx = static_cast<double>(alpha) / 64.0 + 1.0;
  const auto wrapped =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "alpha beta",
                            .widthPx = widthPx,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  REQUIRE(wrapped.lines().size() == 2);
  CHECK(wrapped.lines()[0].textEnd == 6);
  CHECK(wrapped.lines()[0].contentWidth == alpha);
  CHECK(wrapped.lines()[1].textBegin == 6);
}

TEST_CASE("trailing spaces do not change the width of a word")
{
  auto face = loadFace();
  CHECK(widthOf(face, "word    ") == widthOf(face, "word"));
}

TEST_CASE("a line that fits exactly is not wrapped")
{
  auto face = loadFace();
  const auto exact = static_cast<double>(widthOf(face, "ab")) / 64.0;
  CHECK(layoutOf(LayoutOfSpec{.face = face,
                              .text = "ab",
                              .widthPx = exact,
                              .direction = ParagraphDirection::automatic,
                              .alignment = ParagraphAlignment::start})
            .lines()
            .size() == 1);
}

TEST_CASE("a word wider than the line breaks at grapheme boundaries")
{
  auto face = loadFace();
  const auto text = std::string_view{"supercalifragilistic"};
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = text,
                            .widthPx = 40.0,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  REQUIRE(layout.lines().size() >= 2);
  CHECK(layout.lines().front().textBegin == 0);
  CHECK(layout.lines().back().textEnd == text.size());
  for (auto index = std::size_t{1}; index < layout.lines().size(); ++index) {
    CHECK(layout.lines()[index].textBegin == layout.lines()[index - 1].textEnd);
  }
  for (const auto& line : layout.lines()) {
    CHECK(line.contentWidth <= 40 * 64);
  }
}

TEST_CASE("a single grapheme wider than the line stays on its own line")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "WW",
                            .widthPx = 1.0,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  REQUIRE(layout.lines().size() == 2);
  CHECK(layout.lines()[0].textEnd == 1);
  CHECK(layout.lines()[1].textEnd == 2);
  CHECK(layout.lines()[0].contentWidth > 64);
}

TEST_CASE("end alignment moves an ltr line to the right edge")
{
  auto face = loadFace();
  constexpr double WIDTH_PX = 200.0;
  const auto content = widthOf(face, "ab");
  const auto slack = static_cast<std::int32_t>(WIDTH_PX * 64) - content;
  const auto start =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "ab",
                            .widthPx = WIDTH_PX,
                            .direction = ParagraphDirection::ltr,
                            .alignment = ParagraphAlignment::start});
  const auto end = layoutOf(LayoutOfSpec{.face = face,
                                         .text = "ab",
                                         .widthPx = WIDTH_PX,
                                         .direction = ParagraphDirection::ltr,
                                         .alignment = ParagraphAlignment::end});
  const auto center =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "ab",
                            .widthPx = WIDTH_PX,
                            .direction = ParagraphDirection::ltr,
                            .alignment = ParagraphAlignment::center});
  CHECK(start.lines()[0].origin == 0);
  CHECK(end.lines()[0].origin == slack);
  CHECK(center.lines()[0].origin == slack / 2);
}

TEST_CASE("start alignment moves an rtl line to the right edge")
{
  auto face = loadFace();
  constexpr double WIDTH_PX = 200.0;
  const auto content = widthOf(face, ALEF_BET);
  const auto slack = static_cast<std::int32_t>(WIDTH_PX * 64) - content;
  const auto start =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = ALEF_BET,
                            .widthPx = WIDTH_PX,
                            .direction = ParagraphDirection::rtl,
                            .alignment = ParagraphAlignment::start});
  const auto end = layoutOf(LayoutOfSpec{.face = face,
                                         .text = ALEF_BET,
                                         .widthPx = WIDTH_PX,
                                         .direction = ParagraphDirection::rtl,
                                         .alignment = ParagraphAlignment::end});
  CHECK(start.lines()[0].origin == slack);
  CHECK(end.lines()[0].origin == 0);
}

TEST_CASE("automatic direction takes the first strong character")
{
  auto face = loadFace();
  CHECK(layoutOf(LayoutOfSpec{.face = face,
                              .text = "\u05D0\u05D1 abc",
                              .widthPx = WIDE_PX,
                              .direction = ParagraphDirection::automatic,
                              .alignment = ParagraphAlignment::start})
            .rightToLeft());
  CHECK_FALSE(layoutOf(LayoutOfSpec{.face = face,
                                    .text = "abc \u05D0",
                                    .widthPx = WIDE_PX,
                                    .direction = ParagraphDirection::automatic,
                                    .alignment = ParagraphAlignment::start})
                  .rightToLeft());
  CHECK_FALSE(layoutOf(LayoutOfSpec{.face = face,
                                    .text = "",
                                    .widthPx = WIDE_PX,
                                    .direction = ParagraphDirection::automatic,
                                    .alignment = ParagraphAlignment::start})
                  .rightToLeft());
  CHECK(layoutOf(LayoutOfSpec{.face = face,
                              .text = "",
                              .widthPx = WIDE_PX,
                              .direction = ParagraphDirection::rtl,
                              .alignment = ParagraphAlignment::start})
            .rightToLeft());
  CHECK(layoutOf(LayoutOfSpec{.face = face,
                              .text = "abc",
                              .widthPx = WIDE_PX,
                              .direction = ParagraphDirection::rtl,
                              .alignment = ParagraphAlignment::start})
            .rightToLeft());
}

TEST_CASE("invalid UTF-8 is rejected with text.paragraph.invalid-utf8")
{
  auto face = loadFace();
  auto layout = ParagraphLayout{};
  const auto result = nacar::text::layoutParagraph(
      paragraphOf(ParagraphOfSpec{.face = face,
                                  .text = "\xFF!",
                                  .widthPx = 100.0,
                                  .direction = ParagraphDirection::automatic,
                                  .alignment = ParagraphAlignment::start}),
      layout);
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::paragraph_errors::INVALID_UTF8));
}

TEST_CASE("a paragraph separator inside the text is rejected")
{
  auto face = loadFace();
  auto layout = ParagraphLayout{};
  const auto result = nacar::text::layoutParagraph(
      paragraphOf(ParagraphOfSpec{.face = face,
                                  .text = "a\nb",
                                  .widthPx = 100.0,
                                  .direction = ParagraphDirection::automatic,
                                  .alignment = ParagraphAlignment::start}),
      layout);
  REQUIRE_FALSE(result.has_value());
  CHECK(
      nacar::is(result.error(), nacar::paragraph_errors::MULTIPLE_PARAGRAPHS));
}

TEST_CASE("an invalid width is rejected with text.paragraph.invalid-width")
{
  auto face = loadFace();
  const auto widths =
      std::array<double, 4>{std::numeric_limits<double>::quiet_NaN(), -1.0,
                            1048577.0, std::numeric_limits<double>::infinity()};
  for (const auto width : widths) {
    auto layout = ParagraphLayout{};
    const auto result = nacar::text::layoutParagraph(
        paragraphOf(ParagraphOfSpec{.face = face,
                                    .text = "ab",
                                    .widthPx = width,
                                    .direction = ParagraphDirection::automatic,
                                    .alignment = ParagraphAlignment::start}),
        layout);
    REQUIRE_FALSE(result.has_value());
    CHECK(nacar::is(result.error(), nacar::paragraph_errors::INVALID_WIDTH));
  }
}

TEST_CASE("an unusable font size is rejected by the font scale")
{
  auto face = loadFace();
  auto layout = ParagraphLayout{};
  auto params =
      paragraphOf(ParagraphOfSpec{.face = face,
                                  .text = "ab",
                                  .widthPx = 100.0,
                                  .direction = ParagraphDirection::automatic,
                                  .alignment = ParagraphAlignment::start});
  params.sizePx = 0.0;
  const auto result = nacar::text::layoutParagraph(params, layout);
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::font_errors::INVALID_SIZE));
}

TEST_CASE("a paragraph too tall for 32-bit positions is rejected")
{
  auto face = loadFace();
  auto layout = ParagraphLayout{};
  const auto text = std::string(8000, 'W');
  auto params =
      paragraphOf(ParagraphOfSpec{.face = face,
                                  .text = text,
                                  .widthPx = 0.0,
                                  .direction = ParagraphDirection::automatic,
                                  .alignment = ParagraphAlignment::start});
  params.sizePx = 4096.0;
  const auto result = nacar::text::layoutParagraph(params, layout);
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::paragraph_errors::TOO_WIDE));
}

TEST_CASE("a failed layout leaves the layout empty")
{
  auto face = loadFace();
  auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "abc",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  REQUIRE_FALSE(layout.lines().empty());
  const auto text = std::string(8000, 'W');
  auto params =
      paragraphOf(ParagraphOfSpec{.face = face,
                                  .text = text,
                                  .widthPx = 0.0,
                                  .direction = ParagraphDirection::automatic,
                                  .alignment = ParagraphAlignment::start});
  params.sizePx = 4096.0;
  const auto result = nacar::text::layoutParagraph(params, layout);
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::paragraph_errors::TOO_WIDE));
  CHECK(layout.lines().empty());
  CHECK(layout.glyphs().empty());
  CHECK(layout.cells().empty());
  CHECK(layout.textSize() == 0);
  CHECK(layout.ascent() == 0);
  CHECK(layout.descent() == 0);
  CHECK(layout.lineHeight() == 0);
  CHECK(layout.width() == 0);
  CHECK(layout.height() == 0);
  CHECK_FALSE(layout.rightToLeft());
  const auto caret = nacar::text::caretPosition(layout, 0);
  REQUIRE_FALSE(caret.has_value());
  CHECK(nacar::is(caret.error(), nacar::paragraph_errors::NOT_LAID_OUT));
}

TEST_CASE("a layout that was never laid out has no caret")
{
  const auto layout = nacar::text::ParagraphLayout{};
  const auto caret = nacar::text::caretPosition(layout, 0);
  REQUIRE_FALSE(caret.has_value());
  CHECK(nacar::is(caret.error(), nacar::paragraph_errors::NOT_LAID_OUT));
}

TEST_CASE("hit testing a layout that was never laid out returns offset 0")
{
  const auto layout = nacar::text::ParagraphLayout{};
  CHECK(nacar::text::hitTest(layout,
                             nacar::text::LayoutPoint{.x = 7, .y = 50}) == 0);
}

TEST_CASE(
    "a selection in a layout that was never laid out is empty or out of range")
{
  const auto layout = nacar::text::ParagraphLayout{};
  const auto empty =
      nacar::text::selectionRects(layout,
                                  nacar::text::SelectionRange{.begin = 0,
                                                              .end = 0});
  REQUIRE(empty.has_value());
  CHECK(empty->empty());
  const auto past =
      nacar::text::selectionRects(layout,
                                  nacar::text::SelectionRange{.begin = 0,
                                                              .end = 1});
  REQUIRE_FALSE(past.has_value());
  CHECK(nacar::is(past.error(), nacar::paragraph_errors::OFFSET_OUT_OF_RANGE));
}

TEST_CASE("an emergency line takes as many graphemes as fit")
{
  auto face = loadFace();
  const auto text = std::string_view{"supercalifragilistic"};
  constexpr double WIDTH_PX = 40.0;
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = text,
                            .widthPx = WIDTH_PX,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  const auto lines = layout.lines();
  REQUIRE(lines.size() >= 2);
  for (auto index = std::size_t{0}; index + 1 < lines.size(); ++index) {
    const auto line = lines[index];
    const auto withNext =
        text.substr(line.textBegin,
                    lines[index + 1].textBegin + 1 - line.textBegin);
    CHECK(widthOf(face, withNext) > static_cast<std::int32_t>(WIDTH_PX * 64));
  }
}
