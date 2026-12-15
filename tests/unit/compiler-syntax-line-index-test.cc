#include "compiler/syntax/line-index.hxx"
#include "compiler/syntax/syntax-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>

namespace
{
using nacar::syntax::LineColumn;
using nacar::syntax::LineIndex;

LineColumn at(const LineIndex& index, std::uint32_t offset)
{
  const auto result = index.lineColumnOf(offset);
  REQUIRE(result.has_value());
  return *result;
}
}

TEST_CASE("an empty source has one line and offset zero is line one column one")
{
  const auto index = LineIndex{""};
  CHECK(index.lineCount() == 1);
  CHECK(at(index, 0) == LineColumn{.line = 1, .column = 1});
}

TEST_CASE("offsets in an ASCII source map to lines and columns")
{
  const auto index = LineIndex{"ab\ncd\n\nx"};
  CHECK(index.lineCount() == 4);
  CHECK(at(index, 0) == LineColumn{.line = 1, .column = 1});
  CHECK(at(index, 1) == LineColumn{.line = 1, .column = 2});
  CHECK(at(index, 2) == LineColumn{.line = 1, .column = 3});
  CHECK(at(index, 3) == LineColumn{.line = 2, .column = 1});
  CHECK(at(index, 5) == LineColumn{.line = 2, .column = 3});
  CHECK(at(index, 6) == LineColumn{.line = 3, .column = 1});
  CHECK(at(index, 7) == LineColumn{.line = 4, .column = 1});
}

TEST_CASE("a final line without a newline is a line with the last column")
{
  const auto index = LineIndex{"ab\ncd"};
  CHECK(index.lineCount() == 2);
  CHECK(at(index, 4) == LineColumn{.line = 2, .column = 2});
  CHECK(at(index, 5) == LineColumn{.line = 2, .column = 3});
}

TEST_CASE("a source ending with a newline has an empty last line at its end")
{
  const auto index = LineIndex{"a\n"};
  CHECK(index.lineCount() == 2);
  CHECK(at(index, 2) == LineColumn{.line = 2, .column = 1});
}

TEST_CASE("columns count code points in multi-byte UTF-8")
{
  const auto index = LineIndex{"a\xE2\x82\xAC"
                               "b\n\xC3\xA9x"};
  CHECK(at(index, 1) == LineColumn{.line = 1, .column = 2});
  CHECK(at(index, 4) == LineColumn{.line = 1, .column = 3});
  CHECK(at(index, 5) == LineColumn{.line = 1, .column = 4});
  CHECK(at(index, 6) == LineColumn{.line = 2, .column = 1});
  CHECK(at(index, 8) == LineColumn{.line = 2, .column = 2});
  CHECK(at(index, 9) == LineColumn{.line = 2, .column = 3});
}

TEST_CASE("an offset inside a multi-byte sequence counts the whole sequence")
{
  const auto index = LineIndex{"a\xE2\x82\xAC"};
  CHECK(at(index, 2) == LineColumn{.line = 1, .column = 3});
}

TEST_CASE("an invalid UTF-8 byte counts as one column")
{
  const auto index = LineIndex{"\xFF"
                               "a"};
  CHECK(at(index, 1) == LineColumn{.line = 1, .column = 2});
  CHECK(at(index, 2) == LineColumn{.line = 1, .column = 3});
}

TEST_CASE("CRLF is one line break and the next line starts after the LF")
{
  const auto index = LineIndex{"a\r\nb"};
  CHECK(index.lineCount() == 2);
  CHECK(at(index, 1) == LineColumn{.line = 1, .column = 2});
  CHECK(at(index, 2) == LineColumn{.line = 1, .column = 3});
  CHECK(at(index, 3) == LineColumn{.line = 2, .column = 1});
}

TEST_CASE("a lone carriage return is not a line break")
{
  const auto index = LineIndex{"a\rb"};
  CHECK(index.lineCount() == 1);
  CHECK(at(index, 2) == LineColumn{.line = 1, .column = 3});
}

TEST_CASE("an offset past the end of the source is an error")
{
  const auto index = LineIndex{"ab"};
  const auto result = index.lineColumnOf(3);
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::syntax_errors::OFFSET_OUT_OF_RANGE));
}

TEST_CASE("the offset at the end of the source is valid")
{
  const auto index = LineIndex{"ab"};
  CHECK(at(index, 2) == LineColumn{.line = 1, .column = 3});
}
