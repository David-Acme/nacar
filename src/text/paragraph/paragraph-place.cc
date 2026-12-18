#include "text/font-face.hxx"
#include "text/paragraph/paragraph-bidi.hxx"
#include "text/paragraph/paragraph-errors.hxx"
#include "text/paragraph/paragraph-state.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <tl/expected.hpp>

namespace nacar::text
{
namespace
{
constexpr std::int64_t POSITION_LIMIT = 1'073'741'824;

struct ScaledUnitsSpec
{
  std::int64_t units = 0;
  std::int64_t scale = 0;
  std::int64_t unitsPerEm = 0;
};

std::int64_t scaledUnits(ScaledUnitsSpec spec)
{
  const auto [units, scale, unitsPerEm] = spec;
  const auto product = units * scale;
  const auto half = unitsPerEm / 2;
  return product >= 0 ? (product + half) / unitsPerEm
                      : (product - half) / unitsPerEm;
}

std::size_t cellIndexOf(const ParagraphState& state, std::uint32_t offset)
{
  const auto upper =
      std::ranges::upper_bound(state.cells, offset, std::ranges::less{},
                               &GraphemeCell::textBegin);
  return static_cast<std::size_t>(upper - state.cells.begin()) - 1;
}

bool withinLimit(std::int64_t value)
{
  return value > -POSITION_LIMIT && value < POSITION_LIMIT;
}
}

Result<void> placeParagraph(const ParagraphParams& params,
                            ParagraphState& state)
{
  const auto scale = fontScaleFromPixels(params.sizePx);
  if (!scale) {
    return tl::unexpected<Error>{scale.error()};
  }
  const auto metrics = params.face.metrics();
  const auto unitsPerEm = static_cast<std::int64_t>(metrics.unitsPerEm);
  const auto fontScale = static_cast<std::int64_t>(scale.value());
  state.ascent = static_cast<std::int32_t>(
      scaledUnits(ScaledUnitsSpec{.units = metrics.ascender,
                                  .scale = fontScale,
                                  .unitsPerEm = unitsPerEm}));
  state.descent = static_cast<std::int32_t>(
      -scaledUnits(ScaledUnitsSpec{.units = metrics.descender,
                                   .scale = fontScale,
                                   .unitsPerEm = unitsPerEm}));
  const auto lineGap = static_cast<std::int32_t>(
      scaledUnits(ScaledUnitsSpec{.units = metrics.lineGap,
                                  .scale = fontScale,
                                  .unitsPerEm = unitsPerEm}));
  state.lineHeight = state.ascent + state.descent + lineGap;

  const auto text = params.text;
  state.rightToLeft = text.empty() ? params.direction == ParagraphDirection::rtl
                                   : state.bidi.rightToLeft();
  const auto maxWidth = static_cast<std::int64_t>(
      std::llround(params.widthPx * POSITION_UNITS_PER_PIXEL));
  const auto levels = state.bidi.levels();
  state.glyphs.clear();
  state.width = 0;

  for (auto lineIndex = std::size_t{0}; lineIndex < state.lines.size();
       ++lineIndex) {
    auto& line = state.lines[lineIndex];
    const auto top = static_cast<std::int64_t>(lineIndex) * state.lineHeight;
    if (!withinLimit(top)) {
      return fail(paragraph_errors::TOO_WIDE);
    }
    line.top = static_cast<std::int32_t>(top);
    line.glyphBegin = static_cast<std::uint32_t>(state.glyphs.size());
    auto pen = std::int64_t{0};
    if (!text.empty()) {
      const auto lastCell = cellIndexOf(state, line.textEnd - 1);
      const auto contentEnd =
          std::max(line.textBegin, state.contentEnd[lastCell]);
      for (auto cell = cellIndexOf(state, line.textBegin);
           cell < state.cells.size() &&
           state.cells[cell].textBegin < line.textEnd;
           ++cell) {
        state.cells[cell].line = static_cast<std::uint32_t>(lineIndex);
        state.cells[cell].rightToLeft =
            (levels[state.cells[cell].textBegin] & 1U) != 0;
      }
      if (auto runs = state.bidi.visualRuns(LineSpan{.begin = line.textBegin,
                                                     .end = line.textEnd},
                                            state.runs);
          !runs) {
        return tl::unexpected<Error>{runs.error()};
      }
      const auto emitItem = [&state, &pen,
                             contentEnd](const ParagraphItem& item,
                                         const BidiRun& run) {
        for (auto index = item.glyphBegin; index < item.glyphEnd; ++index) {
          const auto& glyph = state.shaped[index];
          if (glyph.cluster < run.begin ||
              glyph.cluster >= run.begin + run.length) {
            continue;
          }
          const auto advance =
              glyph.cluster >= contentEnd ? std::int32_t{0} : glyph.xAdvance;
          state.glyphs.push_back(
              PlacedGlyph{.glyphId = glyph.glyphId,
                          .cluster = glyph.cluster,
                          .x = static_cast<std::int32_t>(pen),
                          .y = -glyph.yOffset,
                          .advance = advance});
          pen += advance;
        }
      };
      for (const auto& run : state.runs) {
        const auto first = std::ranges::upper_bound(state.items, run.begin,
                                                    std::ranges::less{},
                                                    &ParagraphItem::textEnd);
        const auto last =
            std::ranges::lower_bound(state.items, run.begin + run.length,
                                     std::ranges::less{},
                                     &ParagraphItem::textBegin);
        if ((run.level & 1U) != 0) {
          for (auto item = last; item != first;) {
            --item;
            emitItem(*item, run);
          }
        }
        else {
          for (auto item = first; item != last; ++item) {
            emitItem(*item, run);
          }
        }
      }
      if (!withinLimit(pen)) {
        return fail(paragraph_errors::TOO_WIDE);
      }
    }

    line.contentWidth = static_cast<std::int32_t>(pen);
    state.width = std::max(state.width, line.contentWidth);
    const auto slack = std::max<std::int64_t>(0, maxWidth - pen);
    auto origin = std::int64_t{0};
    if (params.alignment == ParagraphAlignment::center) {
      origin = slack / 2;
    }
    else {
      const auto flushRight = params.alignment == ParagraphAlignment::start
                                  ? state.rightToLeft
                                  : !state.rightToLeft;
      origin = flushRight ? slack : 0;
    }
    line.origin = static_cast<std::int32_t>(origin);
    for (auto index = line.glyphBegin; index < state.glyphs.size(); ++index) {
      auto& glyph = state.glyphs[index];
      glyph.x = static_cast<std::int32_t>(glyph.x + origin);
      glyph.y = static_cast<std::int32_t>(line.top + state.ascent + glyph.y);
      auto& cell = state.cells[cellIndexOf(state, glyph.cluster)];
      cell.left = std::min(cell.left, glyph.x);
      cell.right = std::max(cell.right, glyph.x + glyph.advance);
    }
    line.glyphEnd = static_cast<std::uint32_t>(state.glyphs.size());
  }

  for (auto cell = std::size_t{0}; cell < state.cells.size(); ++cell) {
    auto& current = state.cells[cell];
    if (current.left <= current.right) {
      continue;
    }
    const auto sameLine =
        cell > 0 && state.cells[cell - 1].line == current.line;
    const auto anchor = sameLine ? state.cells[cell - 1].left
                                 : state.lines[current.line].origin;
    current.left = anchor;
    current.right = anchor;
  }

  state.height = static_cast<std::int32_t>(
      static_cast<std::int64_t>(state.lines.size()) * state.lineHeight);
  return {};
}
}
