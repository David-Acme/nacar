#include "paragraph-test-data.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-query.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

using nacar::text::FontFace;
using nacar::text::ParagraphAlignment;
using nacar::text::ParagraphDirection;
using nacar::text::ParagraphLayout;
using nacar::text::ParagraphParams;

namespace
{
constexpr double SIZE_PX = 16.0;

FontFace loadFace()
{
  auto face = FontFace::load(nacar::test::paragraphTestFontBytes(),
                             nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  return std::move(face).value();
}
}

TEST_CASE("corpus paragraphs lay out into contiguous lines and glyph runs")
{
  auto face = loadFace();
  const auto name =
      GENERATE(as<std::string_view>{}, "01-en.txt", "02-ar-numbers.txt",
               "03-he.txt", "04-hi.txt", "05-th.txt", "06-zh.txt",
               "07-emoji-zwj.txt", "08-combining.txt", "09-mixed-bidi.txt");
  const auto widthPx = GENERATE(240.0, 480.0);
  const auto text = nacar::test::paragraphCorpusText(name);
  REQUIRE_FALSE(text.empty());

  auto layout = ParagraphLayout{};
  const auto result = nacar::text::layoutParagraph(
      ParagraphParams{.face = face,
                      .sizePx = SIZE_PX,
                      .text = text,
                      .widthPx = widthPx,
                      .direction = ParagraphDirection::automatic,
                      .alignment = ParagraphAlignment::start},
      layout);
  REQUIRE(result.has_value());

  const auto lines = layout.lines();
  const auto glyphs = layout.glyphs();
  const auto cells = layout.cells();
  REQUIRE_FALSE(lines.empty());
  CHECK(lines.front().textBegin == 0);
  CHECK(lines.back().textEnd == text.size());
  CHECK(lines.back().glyphEnd == glyphs.size());
  CHECK(layout.height() ==
        static_cast<std::int32_t>(lines.size()) * layout.lineHeight());

  auto widest = std::int32_t{0};
  for (auto index = std::size_t{0}; index < lines.size(); ++index) {
    const auto& line = lines[index];
    CHECK(line.textBegin < line.textEnd);
    if (index > 0) {
      CHECK(line.textBegin == lines[index - 1].textEnd);
      CHECK(line.glyphBegin == lines[index - 1].glyphEnd);
    }
    auto advance = std::int64_t{0};
    for (auto glyph = line.glyphBegin; glyph < line.glyphEnd; ++glyph) {
      advance += glyphs[glyph].advance;
      CHECK(glyphs[glyph].cluster >= line.textBegin);
      CHECK(glyphs[glyph].cluster < line.textEnd);
    }
    CHECK(advance == line.contentWidth);
    widest = std::max(widest, line.contentWidth);
    auto cellsOnLine = std::size_t{0};
    for (const auto& cell : cells) {
      cellsOnLine += cell.line == index ? 1 : 0;
    }
    if (cellsOnLine > 1) {
      CHECK(line.contentWidth <= static_cast<std::int64_t>(widthPx * 64));
    }
  }
  CHECK(layout.width() == widest);

  for (auto index = std::size_t{1}; index < cells.size(); ++index) {
    CHECK(cells[index].textBegin > cells[index - 1].textBegin);
    CHECK(cells[index].line >= cells[index - 1].line);
  }
  for (const auto& cell : cells) {
    CHECK(cell.left <= cell.right);
    const auto caret = nacar::text::caretPosition(layout, cell.textBegin);
    REQUIRE(caret.has_value());
    CHECK(caret.value().line == cell.line);
  }
}

TEST_CASE("corpus paragraphs break at the golden line starts")
{
  auto face = loadFace();
  struct GoldenBreaks
  {
    std::string_view file;
    double widthPx;
    std::vector<std::uint32_t> lineStarts;
  };
  const auto golden = std::vector<GoldenBreaks>{
      {.file = "01-en.txt",
       .widthPx = 240.0,
       .lineStarts = {0, 31, 62, 86, 119, 151}},
      {.file = "01-en.txt", .widthPx = 480.0, .lineStarts = {0, 62, 122}},
      {.file = "02-ar-numbers.txt",
       .widthPx = 240.0,
       .lineStarts = {0, 62, 118, 189}},
      {.file = "02-ar-numbers.txt", .widthPx = 480.0, .lineStarts = {0, 118}},
      {.file = "03-he.txt", .widthPx = 240.0, .lineStarts = {0, 45, 88, 139}},
      {.file = "03-he.txt", .widthPx = 480.0, .lineStarts = {0, 101}},
      {.file = "09-mixed-bidi.txt",
       .widthPx = 240.0,
       .lineStarts = {0, 35, 67, 96, 122}},
      {.file = "09-mixed-bidi.txt",
       .widthPx = 480.0,
       .lineStarts = {0, 74, 128}},
  };
  for (const auto& entry : golden) {
    INFO(entry.file << " at " << entry.widthPx << " px");
    const auto text = nacar::test::paragraphCorpusText(entry.file);
    auto layout = ParagraphLayout{};
    const auto result = nacar::text::layoutParagraph(
        ParagraphParams{.face = face,
                        .sizePx = SIZE_PX,
                        .text = text,
                        .widthPx = entry.widthPx,
                        .direction = ParagraphDirection::automatic,
                        .alignment = ParagraphAlignment::start},
        layout);
    REQUIRE(result.has_value());
    auto starts = std::vector<std::uint32_t>{};
    for (const auto& line : layout.lines()) {
      starts.push_back(line.textBegin);
    }
    CHECK(starts == entry.lineStarts);
  }
}
