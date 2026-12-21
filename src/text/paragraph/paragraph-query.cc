#include "text/paragraph/paragraph-query.hxx"

#include "text/paragraph/paragraph-errors.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <nacar/base/error/result.hxx>
#include <span>
#include <vector>

namespace nacar::text
{
namespace
{
std::int32_t leadingX(const GraphemeCell& cell)
{
  return cell.rightToLeft ? cell.right : cell.left;
}

std::int32_t trailingX(const GraphemeCell& cell)
{
  return cell.rightToLeft ? cell.left : cell.right;
}

std::size_t cellStartingAt(std::span<const GraphemeCell> cells,
                           std::uint32_t offset)
{
  const auto found =
      std::ranges::lower_bound(cells, offset, std::ranges::less{},
                               &GraphemeCell::textBegin);
  if (found == cells.end() || found->textBegin != offset) {
    return cells.size();
  }
  return static_cast<std::size_t>(found - cells.begin());
}

struct CaretAtSpec
{
  const ParagraphLayout& layout;
  std::int32_t x = 0;
  std::uint32_t line = 0;
};

Caret caretAt(CaretAtSpec spec)
{
  const auto [layout, x, line] = spec;
  return Caret{.x = x,
               .top = layout.lines()[line].top,
               .height = layout.lineHeight(),
               .line = line};
}
}

Result<Caret> caretPosition(const ParagraphLayout& layout, std::size_t offset)
{
  if (layout.lines().empty()) {
    return fail(paragraph_errors::NOT_LAID_OUT);
  }
  if (offset > layout.textSize()) {
    return fail(paragraph_errors::OFFSET_OUT_OF_RANGE);
  }
  const auto cells = layout.cells();
  if (cells.empty()) {
    return caretAt(CaretAtSpec{.layout = layout,
                               .x = layout.lines().front().origin,
                               .line = 0});
  }
  if (offset == layout.textSize()) {
    const auto& last = cells.back();
    return caretAt(
        CaretAtSpec{.layout = layout, .x = trailingX(last), .line = last.line});
  }
  const auto index = cellStartingAt(cells, static_cast<std::uint32_t>(offset));
  if (index == cells.size()) {
    return fail(paragraph_errors::NOT_A_BOUNDARY);
  }
  return caretAt(CaretAtSpec{.layout = layout,
                             .x = leadingX(cells[index]),
                             .line = cells[index].line});
}

std::size_t hitTest(const ParagraphLayout& layout, LayoutPoint point)
{
  const auto lines = layout.lines();
  if (lines.empty()) {
    return 0;
  }
  const auto lineHeight = layout.lineHeight();
  auto lineIndex = std::size_t{0};
  if (lineHeight > 0 && point.y > 0) {
    lineIndex = std::min(static_cast<std::size_t>(point.y / lineHeight),
                         lines.size() - 1);
  }
  const auto& line = lines[lineIndex];
  const auto cells = layout.cells();

  auto bestOffset = static_cast<std::size_t>(line.textBegin);
  auto bestDistance = std::int64_t{-1};
  const auto consider = [&](std::int32_t x, std::size_t offset) {
    const auto distance = std::abs(static_cast<std::int64_t>(x) - point.x);
    if (bestDistance < 0 || distance <= bestDistance) {
      bestDistance = distance;
      bestOffset = offset;
    }
  };

  auto lastOnLine = static_cast<const GraphemeCell*>(nullptr);
  for (auto index = cellStartingAt(cells, line.textBegin);
       index < cells.size() && cells[index].textBegin < line.textEnd; ++index) {
    consider(leadingX(cells[index]), cells[index].textBegin);
    lastOnLine = &cells[index];
  }
  consider(lastOnLine != nullptr ? trailingX(*lastOnLine) : line.origin,
           line.textEnd);
  return bestOffset;
}

Result<std::vector<LayoutRect>> selectionRects(const ParagraphLayout& layout,
                                               SelectionRange range)
{
  if (range.begin > range.end || range.end > layout.textSize()) {
    return fail(paragraph_errors::OFFSET_OUT_OF_RANGE);
  }
  auto rects = std::vector<LayoutRect>{};
  if (range.begin == range.end) {
    return rects;
  }
  const auto cells = layout.cells();
  const auto begin = static_cast<std::uint32_t>(range.begin);
  const auto end = static_cast<std::uint32_t>(range.end);
  if (cellStartingAt(cells, begin) == cells.size() ||
      (end < layout.textSize() && cellStartingAt(cells, end) == cells.size())) {
    return fail(paragraph_errors::NOT_A_BOUNDARY);
  }

  auto selected = std::vector<GraphemeCell>{};
  for (const auto& cell : cells) {
    if (cell.textBegin >= begin && cell.textBegin < end &&
        cell.right > cell.left) {
      selected.push_back(cell);
    }
  }
  std::ranges::sort(selected, [](const GraphemeCell& a, const GraphemeCell& b) {
    if (a.line != b.line) {
      return a.line < b.line;
    }
    if (a.left != b.left) {
      return a.left < b.left;
    }
    return a.textBegin < b.textBegin;
  });

  const auto lineHeight = layout.lineHeight();
  auto currentLine = std::uint32_t{0};
  auto hasCurrent = false;
  for (const auto& cell : selected) {
    const auto top = layout.lines()[cell.line].top;
    if (hasCurrent && cell.line == currentLine &&
        cell.left <= rects.back().right) {
      rects.back().right = std::max(rects.back().right, cell.right);
      continue;
    }
    rects.push_back(LayoutRect{.left = cell.left,
                               .top = top,
                               .right = cell.right,
                               .bottom = top + lineHeight});
    currentLine = cell.line;
    hasCurrent = true;
  }
  return rects;
}
}
