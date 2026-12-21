#pragma once

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::syntax
{
struct LineColumn
{
  std::uint32_t line = 1;
  std::uint32_t column = 1;

  friend bool operator==(const LineColumn&, const LineColumn&) = default;
};

class LineIndex
{
public:
  explicit LineIndex(std::string_view source);

  Result<LineColumn> lineColumnOf(std::uint32_t offset) const;
  std::uint32_t lineCount() const;

private:
  std::string_view source_;
  std::vector<std::uint32_t> lineStarts_;
};
}
