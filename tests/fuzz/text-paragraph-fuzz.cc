#include "paragraphFuzzFiles.hxx"
#include "text/font-face.hxx"
#include "text/paragraph/paragraph-errors.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-query.hxx"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/utf8.hxx>
#include <span>
#include <string_view>
#include <vector>

namespace
{
constexpr auto HEADER_BYTES = std::size_t{3};
constexpr auto SIZE_CHOICES = std::array<double, 4>{8.0, 16.0, 33.0, 4096.0};
constexpr auto WIDTH_CHOICES =
    std::array<double, 8>{std::numeric_limits<double>::quiet_NaN(),
                          -1.0,
                          0.0,
                          1.0,
                          64.0,
                          240.0,
                          1048576.0,
                          1048577.0};

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

std::span<const std::byte> fontBytes()
{
  for (const auto& file : nacar::test::paragraphFuzzFiles()) {
    if (file.name == "nacar-test-bidi.ttf") {
      return std::as_bytes(file.bytes);
    }
  }
  return {};
}

void checkLayout(const nacar::text::ParagraphLayout& layout,
                 std::string_view text)
{
  const auto lines = layout.lines();
  const auto glyphs = layout.glyphs();
  const auto cells = layout.cells();
  require(!lines.empty());
  require(lines.front().textBegin == 0);
  require(lines.back().textEnd == text.size());
  require(lines.back().glyphEnd == glyphs.size());
  for (auto index = std::size_t{0}; index < lines.size(); ++index) {
    const auto& line = lines[index];
    require(line.textBegin <= line.textEnd);
    if (index > 0) {
      require(line.textBegin == lines[index - 1].textEnd);
      require(line.glyphBegin == lines[index - 1].glyphEnd);
    }
    auto advance = std::int64_t{0};
    for (auto glyph = line.glyphBegin; glyph < line.glyphEnd; ++glyph) {
      advance += glyphs[glyph].advance;
      require(glyphs[glyph].cluster >= line.textBegin);
      require(glyphs[glyph].cluster < line.textEnd);
    }
    require(advance == line.contentWidth);
  }
  for (auto index = std::size_t{0}; index < cells.size(); ++index) {
    require(cells[index].left <= cells[index].right);
    if (index > 0) {
      require(cells[index].textBegin > cells[index - 1].textBegin);
      require(cells[index].line >= cells[index - 1].line);
    }
    const auto caret =
        nacar::text::caretPosition(layout, cells[index].textBegin);
    require(caret.has_value());
    require(caret.value().line == cells[index].line);
  }
  const auto rects = nacar::text::selectionRects(
      layout,
      nacar::text::SelectionRange{.begin = 0, .end = layout.textSize()});
  require(rects.has_value());
  const auto offset =
      nacar::text::hitTest(layout,
                           nacar::text::LayoutPoint{.x = 0,
                                                    .y = layout.lineHeight()});
  require(offset <= layout.textSize());
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  if (size < HEADER_BYTES) {
    return 0;
  }
  static auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  require(face.has_value());

  const auto text =
      std::string_view{reinterpret_cast<const char*>(data + HEADER_BYTES),
                       size - HEADER_BYTES};
  const auto params = nacar::text::ParagraphParams{
      .face = face.value(),
      .sizePx = SIZE_CHOICES[data[0] % SIZE_CHOICES.size()],
      .text = text,
      .widthPx = WIDTH_CHOICES[data[1] % WIDTH_CHOICES.size()],
      .direction = static_cast<nacar::text::ParagraphDirection>(data[2] % 3),
      .alignment =
          static_cast<nacar::text::ParagraphAlignment>((data[2] >> 2) % 3)};

  auto layout = nacar::text::ParagraphLayout{};
  const auto result = nacar::text::layoutParagraph(params, layout);
  if (!result) {
    const auto& error = result.error();
    require(nacar::is(error, nacar::paragraph_errors::INVALID_UTF8) ||
            nacar::is(error, nacar::paragraph_errors::MULTIPLE_PARAGRAPHS) ||
            nacar::is(error, nacar::paragraph_errors::INVALID_WIDTH) ||
            nacar::is(error, nacar::paragraph_errors::TOO_WIDE));
    return 0;
  }
  checkLayout(layout, text);
  return 0;
}
