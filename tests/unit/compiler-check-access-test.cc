#include "compiler/check/check.hxx"
#include "compiler/syntax/parser.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>

namespace
{
using nacar::check::CheckOutput;

nacar::Result<CheckOutput> checkText(std::string_view source)
{
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  return nacar::check::check(*parsed);
}

std::string spanText(std::string_view source,
                     const nacar::check::CheckDiagnostic& diagnostic)
{
  return std::string{source.substr(diagnostic.begin, diagnostic.length)};
}
}

TEST_CASE(
    "writing an in property of the root is rejected, out and inout are not",
    "[compiler-check][access]")
{
  const auto source = std::string_view{R"(export component Sized {
    in property a: length
    out property b: length
    inout property c: length
    a: 1dp
    b: 2dp
    c: 3dp
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  const auto& diagnostic = checked->diagnostics.front();
  CHECK(diagnostic.code->code == "check.write-in-property");
  CHECK(diagnostic.position.line == 5);
  CHECK(diagnostic.position.column == 5);
  CHECK(spanText(source, diagnostic) == "a");
}

TEST_CASE(
    "writing an out property of a child is rejected, in and inout are not",
    "[compiler-check][access]")
{
  const auto source = std::string_view{R"(export component Badge {
    in property label: string
    out property count: length = 0
    inout property tint: length = 0
}

export component Host {
    Badge {
        id: badge
        label: "new"
        count: 3dp
        tint: 4dp
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  const auto& diagnostic = checked->diagnostics.front();
  CHECK(diagnostic.code->code == "check.write-out-property");
  CHECK(diagnostic.position.line == 11);
  CHECK(diagnostic.position.column == 9);
  CHECK(spanText(source, diagnostic) == "count");
}

TEST_CASE("a child property with no qualifier or private is not accessible",
          "[compiler-check][access]")
{
  const auto source = std::string_view{R"(export component Badge {
    property plain: bool
    private property secret: bool = true
}

export component Host {
    Badge {
        plain: false
        secret: true
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 2);
  const auto& first = checked->diagnostics[0];
  CHECK(first.code->code == "check.not-accessible");
  CHECK(first.position.line == 8);
  CHECK(first.position.column == 9);
  CHECK(spanText(source, first) == "plain");
  const auto& second = checked->diagnostics[1];
  CHECK(second.code->code == "check.not-accessible");
  CHECK(second.position.line == 9);
  CHECK(second.position.column == 9);
  CHECK(spanText(source, second) == "secret");
}
