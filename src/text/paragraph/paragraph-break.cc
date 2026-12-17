#include "text/paragraph/paragraph-state.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <harfbuzz/hb.h>
#include <limits>
#include <linebreak.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/grapheme.hxx>
#include <nacar/base/text/utf8.hxx>
#include <string_view>
#include <tl/expected.hpp>

namespace nacar::text
{
namespace
{
constexpr auto BREAK_MUST = static_cast<std::uint8_t>(LINEBREAK_MUSTBREAK);
constexpr auto BREAK_ALLOW = static_cast<std::uint8_t>(LINEBREAK_ALLOWBREAK);
constexpr auto NO_CELL = std::numeric_limits<std::size_t>::max();

bool isHangingSpace(char32_t value)
{
  if (value == U' ' || value == U'\t') {
    return true;
  }
  if (value == U'\u00A0' || value == U'\u2007' || value == U'\u202F') {
    return false;
  }
  return hb_unicode_general_category(hb_unicode_funcs_get_default(),
                                     static_cast<hb_codepoint_t>(value)) ==
         HB_UNICODE_GENERAL_CATEGORY_SPACE_SEPARATOR;
}

Result<void> buildCells(std::string_view text, ParagraphState& state)
{
  state.cells.clear();
  const auto ranges = graphemes(text);
  if (!ranges) {
    return tl::unexpected<Error>{ranges.error()};
  }
  for (const auto grapheme : *ranges) {
    state.cells.push_back(
        GraphemeCell{.textBegin = static_cast<std::uint32_t>(grapheme.data() -
                                                             text.data()),
                     .line = 0,
                     .left = std::numeric_limits<std::int32_t>::max(),
                     .right = std::numeric_limits<std::int32_t>::min(),
                     .rightToLeft = false});
  }
  return {};
}
}

Result<void> breakParagraph(const ParagraphParams& params,
                            ParagraphState& state)
{
  const auto text = params.text;
  state.textSize = text.size();
  state.lines.clear();
  state.cells.clear();
  state.breakAfter.clear();
  state.contentEnd.clear();
  if (text.empty()) {
    state.lines.push_back(ParagraphLine{.textBegin = 0,
                                        .textEnd = 0,
                                        .glyphBegin = 0,
                                        .glyphEnd = 0,
                                        .origin = 0,
                                        .contentWidth = 0,
                                        .top = 0});
    return {};
  }
  if (auto built = buildCells(text, state); !built) {
    return tl::unexpected<Error>{built.error()};
  }
  const auto cellCount = state.cells.size();
  const auto textEnd = static_cast<std::uint32_t>(text.size());
  const auto endOfCell = [&state, cellCount, textEnd](std::size_t cell) {
    return cell + 1 < cellCount ? state.cells[cell + 1].textBegin : textEnd;
  };

  state.lineBreaks.resize(text.size());
  set_linebreaks_utf8(std::bit_cast<const unsigned char*>(text.data()),
                      text.size(), nullptr, state.lineBreaks.data());
  state.breakAfter.resize(cellCount);
  state.contentEnd.resize(cellCount);
  auto contentEnd = std::uint32_t{0};
  for (auto cell = std::size_t{0}; cell < cellCount; ++cell) {
    const auto end = endOfCell(cell);
    state.breakAfter[cell] = static_cast<std::uint8_t>(
        static_cast<unsigned char>(state.lineBreaks[end - 1]));
    const auto first =
        nacar::decodeUtf8(text.substr(state.cells[cell].textBegin));
    if (!first || !isHangingSpace(first->value)) {
      contentEnd = end;
    }
    state.contentEnd[cell] = contentEnd;
  }

  state.advancePrefix.assign(text.size() + 1, 0);
  for (const auto& glyph : state.shaped) {
    state.advancePrefix[glyph.cluster + 1] += glyph.xAdvance;
  }
  for (auto index = std::size_t{1}; index < state.advancePrefix.size();
       ++index) {
    state.advancePrefix[index] += state.advancePrefix[index - 1];
  }
  const auto widthOf = [&state](std::uint32_t lineStart, std::size_t cell) {
    const auto stop = std::max(lineStart, state.contentEnd[cell]);
    return state.advancePrefix[stop] - state.advancePrefix[lineStart];
  };

  const auto maxWidth = static_cast<std::int64_t>(
      std::llround(params.widthPx * POSITION_UNITS_PER_PIXEL));
  auto lineStart = std::uint32_t{0};
  auto firstCell = std::size_t{0};
  auto fit = NO_CELL;
  const auto closeLine = [&](std::size_t lastCell) {
    const auto stop = endOfCell(lastCell);
    state.lines.push_back(ParagraphLine{.textBegin = lineStart,
                                        .textEnd = stop,
                                        .glyphBegin = 0,
                                        .glyphEnd = 0,
                                        .origin = 0,
                                        .contentWidth = 0,
                                        .top = 0});
    lineStart = stop;
    firstCell = lastCell + 1;
    fit = NO_CELL;
  };

  auto cell = std::size_t{0};
  while (cell < cellCount) {
    if (widthOf(lineStart, cell) <= maxWidth) {
      if (state.breakAfter[cell] == BREAK_MUST) {
        closeLine(cell);
        cell = firstCell;
        continue;
      }
      if (state.breakAfter[cell] == BREAK_ALLOW || cell + 1 == cellCount) {
        fit = cell;
      }
      ++cell;
      continue;
    }
    if (fit != NO_CELL) {
      closeLine(fit);
      continue;
    }
    auto split = firstCell;
    for (auto candidate = cell; candidate-- > firstCell;) {
      if (widthOf(lineStart, candidate) <= maxWidth) {
        split = candidate;
        break;
      }
    }
    closeLine(split);
    cell = std::max(cell, firstCell);
  }
  if (lineStart < textEnd) {
    state.lines.push_back(ParagraphLine{.textBegin = lineStart,
                                        .textEnd = textEnd,
                                        .glyphBegin = 0,
                                        .glyphEnd = 0,
                                        .origin = 0,
                                        .contentWidth = 0,
                                        .top = 0});
  }
  return {};
}
}
