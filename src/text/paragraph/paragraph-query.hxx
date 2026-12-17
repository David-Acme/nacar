#pragma once

#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <cstddef>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace nacar::text
{
Result<Caret> caretPosition(const ParagraphLayout& layout, std::size_t offset);
std::size_t hitTest(const ParagraphLayout& layout, LayoutPoint point);
Result<std::vector<LayoutRect>> selectionRects(const ParagraphLayout& layout,
                                               SelectionRange range);
}
