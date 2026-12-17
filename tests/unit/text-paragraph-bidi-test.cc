#include "paragraph-test-data.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/paragraph/paragraph-errors.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-query.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <string_view>
#include <utility>
#include <vector>

using nacar::text::Caret;
using nacar::text::FontFace;
using nacar::text::LayoutPoint;
using nacar::text::ParagraphAlignment;
using nacar::text::ParagraphDirection;
using nacar::text::ParagraphLayout;
using nacar::text::ParagraphParams;
using nacar::text::SelectionRange;

namespace
{
constexpr double SIZE_PX = 16.0;
constexpr double WIDE_PX = 10000.0;
constexpr std::string_view MIXED = "aאבb";
constexpr std::string_view ALEF_BET = "אב";

FontFace loadFace()
{
  auto face = FontFace::load(nacar::test::paragraphTestFontBytes(),
                             nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  return std::move(face).value();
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
      nacar::text::layoutParagraph(ParagraphParams{.face = face,
                                                   .sizePx = SIZE_PX,
                                                   .text = text,
                                                   .widthPx = widthPx,
                                                   .direction = direction,
                                                   .alignment = alignment},
                                   layout);
  REQUIRE(result.has_value());
  return layout;
}

Caret caretAt(const ParagraphLayout& layout, std::size_t offset)
{
  auto caret = nacar::text::caretPosition(layout, offset);
  REQUIRE(caret.has_value());
  return caret.value();
}

std::vector<std::uint32_t> clustersOf(const ParagraphLayout& layout)
{
  auto clusters = std::vector<std::uint32_t>{};
  for (const auto& glyph : layout.glyphs()) {
    clusters.push_back(glyph.cluster);
  }
  return clusters;
}
}

TEST_CASE(
    "an ltr paragraph shows a hebrew run reversed between its latin letters")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = MIXED,
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::ltr,
                            .alignment = ParagraphAlignment::start});
  CHECK(clustersOf(layout) == std::vector<std::uint32_t>{0, 3, 1, 5});
}

TEST_CASE("an rtl paragraph reverses the whole line")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = MIXED,
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::rtl,
                            .alignment = ParagraphAlignment::start});
  CHECK(clustersOf(layout) == std::vector<std::uint32_t>{5, 3, 1, 0});
}

TEST_CASE("glyphs on a line are placed back to back in visual order")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = MIXED,
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::rtl,
                            .alignment = ParagraphAlignment::start});
  const auto glyphs = layout.glyphs();
  REQUIRE(glyphs.size() == 4);
  for (auto index = std::size_t{1}; index < glyphs.size(); ++index) {
    CHECK(glyphs[index].x == glyphs[index - 1].x + glyphs[index - 1].advance);
  }
  CHECK(layout.lines()[0].contentWidth ==
        glyphs.back().x + glyphs.back().advance - layout.lines()[0].origin);
}

TEST_CASE("an rtl caret sits at the leading edge of each grapheme")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = ALEF_BET,
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::rtl,
                            .alignment = ParagraphAlignment::start});
  const auto cells = layout.cells();
  REQUIRE(cells.size() == 2);
  CHECK(caretAt(layout, 0).x == cells[0].right);
  CHECK(caretAt(layout, 2).x == cells[1].right);
  CHECK(caretAt(layout, 4).x == cells[1].left);
  CHECK(caretAt(layout, 0).x > caretAt(layout, 2).x);
  CHECK(caretAt(layout, 2).x > caretAt(layout, 4).x);
}

TEST_CASE("an ltr caret sits at the leading edge of each grapheme")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "ab",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::ltr,
                            .alignment = ParagraphAlignment::start});
  const auto cells = layout.cells();
  REQUIRE(cells.size() == 2);
  CHECK(caretAt(layout, 0).x == 0);
  CHECK(caretAt(layout, 1).x == cells[0].right);
  CHECK(caretAt(layout, 2).x == cells[1].right);
}

TEST_CASE("a caret past the end of the text is out of range")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "ab",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  const auto caret = nacar::text::caretPosition(layout, 3);
  REQUIRE_FALSE(caret.has_value());
  CHECK(nacar::is(caret.error(), nacar::paragraph_errors::OFFSET_OUT_OF_RANGE));
}

TEST_CASE("a caret inside a combining sequence is not a boundary")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "éx",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  for (const auto offset : {std::size_t{1}, std::size_t{2}}) {
    const auto caret = nacar::text::caretPosition(layout, offset);
    REQUIRE_FALSE(caret.has_value());
    CHECK(nacar::is(caret.error(), nacar::paragraph_errors::NOT_A_BOUNDARY));
  }
  CHECK(caretAt(layout, 0).x == 0);
  CHECK(caretAt(layout, 3).line == 0);
  CHECK(caretAt(layout, 4).x > caretAt(layout, 3).x);
}

TEST_CASE("the caret of an empty paragraph is at the origin of the first line")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  const auto caret = caretAt(layout, 0);
  CHECK(caret.x == 0);
  CHECK(caret.top == 0);
  CHECK(caret.height == layout.lineHeight());
  CHECK(caret.line == 0);
}

TEST_CASE("hit testing returns the nearest grapheme boundary")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "ab",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::ltr,
                            .alignment = ParagraphAlignment::start});
  CHECK(nacar::text::hitTest(layout, LayoutPoint{.x = caretAt(layout, 1).x,
                                                 .y = 0}) == 1);
  CHECK(nacar::text::hitTest(layout, LayoutPoint{.x = -1000, .y = 0}) == 0);
  CHECK(nacar::text::hitTest(layout, LayoutPoint{.x = 1000000, .y = 0}) == 2);
}

TEST_CASE("hit testing on an rtl line returns logical offsets")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = ALEF_BET,
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::rtl,
                            .alignment = ParagraphAlignment::start});
  CHECK(nacar::text::hitTest(layout, LayoutPoint{.x = caretAt(layout, 2).x,
                                                 .y = 0}) == 2);
  CHECK(nacar::text::hitTest(layout, LayoutPoint{.x = caretAt(layout, 0).x,
                                                 .y = 0}) == 0);
  CHECK(nacar::text::hitTest(layout, LayoutPoint{.x = caretAt(layout, 4).x,
                                                 .y = 0}) == 4);
  CHECK(nacar::text::hitTest(layout, LayoutPoint{.x = 1000000, .y = 0}) == 0);
  CHECK(nacar::text::hitTest(layout, LayoutPoint{.x = -1000000, .y = 0}) == 4);
}

TEST_CASE("hit testing picks the line by the y coordinate")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "alpha beta gamma delta",
                            .widthPx = 60.0,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  REQUIRE(layout.lines().size() >= 2);
  const auto second = layout.lines()[1];
  CHECK(
      nacar::text::hitTest(layout, LayoutPoint{.x = 0, .y = second.top + 1}) ==
      second.textBegin);
}

TEST_CASE("hit testing an empty paragraph returns zero")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  CHECK(nacar::text::hitTest(layout, LayoutPoint{.x = 500, .y = 500}) == 0);
}

TEST_CASE("a selection across a direction change keeps its visual pieces apart")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = MIXED,
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::ltr,
                            .alignment = ParagraphAlignment::start});
  const auto rects =
      nacar::text::selectionRects(layout, SelectionRange{.begin = 0, .end = 3});
  REQUIRE(rects.has_value());
  REQUIRE(rects.value().size() == 2);
  CHECK(rects.value()[0].left == 0);
  CHECK(rects.value()[0].right == layout.cells()[0].right);
  CHECK(rects.value()[1].left > rects.value()[0].right);
}

TEST_CASE("a selection within one direction is one rectangle")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "abc",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::ltr,
                            .alignment = ParagraphAlignment::start});
  const auto rects =
      nacar::text::selectionRects(layout, SelectionRange{.begin = 0, .end = 3});
  REQUIRE(rects.has_value());
  REQUIRE(rects.value().size() == 1);
  CHECK(rects.value()[0].left == 0);
  CHECK(rects.value()[0].right == layout.cells().back().right);
  CHECK(rects.value()[0].top == 0);
  CHECK(rects.value()[0].bottom == layout.lineHeight());
}

TEST_CASE("a selection of a whole rtl run is one rectangle")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = ALEF_BET,
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::rtl,
                            .alignment = ParagraphAlignment::start});
  const auto rects =
      nacar::text::selectionRects(layout, SelectionRange{.begin = 0, .end = 4});
  REQUIRE(rects.has_value());
  REQUIRE(rects.value().size() == 1);
  CHECK(rects.value()[0].left == layout.cells()[1].left);
  CHECK(rects.value()[0].right == layout.cells()[0].right);
}

TEST_CASE("a selection with an empty range has no rectangles")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "abc",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  const auto rects =
      nacar::text::selectionRects(layout, SelectionRange{.begin = 1, .end = 1});
  REQUIRE(rects.has_value());
  CHECK(rects.value().empty());
}

TEST_CASE("a selection that starts inside a grapheme is rejected")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "éx",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  const auto rects =
      nacar::text::selectionRects(layout, SelectionRange{.begin = 1, .end = 3});
  REQUIRE_FALSE(rects.has_value());
  CHECK(nacar::is(rects.error(), nacar::paragraph_errors::NOT_A_BOUNDARY));
  const auto reversed =
      nacar::text::selectionRects(layout, SelectionRange{.begin = 3, .end = 0});
  REQUIRE_FALSE(reversed.has_value());
  CHECK(nacar::is(reversed.error(),
                  nacar::paragraph_errors::OFFSET_OUT_OF_RANGE));
}

TEST_CASE("a selection across two lines has one rectangle per line")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "alpha beta",
                            .widthPx = 60.0,
                            .direction = ParagraphDirection::automatic,
                            .alignment = ParagraphAlignment::start});
  REQUIRE(layout.lines().size() == 2);
  const auto rects =
      nacar::text::selectionRects(layout,
                                  SelectionRange{.begin = 0,
                                                 .end = layout.textSize()});
  REQUIRE(rects.has_value());
  REQUIRE(rects.value().size() == 2);
  CHECK(rects.value()[0].top == 0);
  CHECK(rects.value()[1].top == layout.lineHeight());
}

TEST_CASE("items of one rtl run are laid out in reverse logical order")
{
  auto face = loadFace();
  const auto layout =
      layoutOf(LayoutOfSpec{.face = face,
                            .text = "\u05D0\u0627",
                            .widthPx = WIDE_PX,
                            .direction = ParagraphDirection::rtl,
                            .alignment = ParagraphAlignment::start});
  CHECK(clustersOf(layout) == std::vector<std::uint32_t>{2, 0});
}
