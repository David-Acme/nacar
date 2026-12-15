#include "compiler/syntax/line-index.hxx"

#include "compiler/syntax/syntax-errors.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/utf8.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::syntax
{
LineIndex::LineIndex(std::string_view source) : source_{source}, lineStarts_{0}
{
  for (auto index = std::size_t{0}; index < source.size(); ++index) {
    if (source[index] == '\n') {
      lineStarts_.push_back(static_cast<std::uint32_t>(index + 1));
    }
  }
}

Result<LineColumn> LineIndex::lineColumnOf(std::uint32_t offset) const
{
  if (offset > source_.size()) {
    return fail(syntax_errors::OFFSET_OUT_OF_RANGE,
                "offset " + std::to_string(offset) + " is past the end");
  }
  const auto next =
      std::upper_bound(lineStarts_.begin(), lineStarts_.end(), offset);
  const auto lineIndex =
      static_cast<std::uint32_t>(next - lineStarts_.begin()) - 1;
  auto position = static_cast<std::size_t>(lineStarts_[lineIndex]);
  auto column = std::uint32_t{1};
  while (position < offset) {
    const auto decoded = decodeUtf8(source_.substr(position));
    position += decoded ? decoded->size : 1;
    ++column;
  }
  return LineColumn{.line = lineIndex + 1, .column = column};
}

std::uint32_t LineIndex::lineCount() const
{
  return static_cast<std::uint32_t>(lineStarts_.size());
}
}
