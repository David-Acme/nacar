#include "compiler/check/check.hxx"
#include "compiler/syntax/parser.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string_view>

namespace
{
void requireOnlyParserReport(std::string_view source, std::string_view code)
{
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  REQUIRE(parsed->diagnostics.size() == 1);
  CHECK(parsed->diagnostics.front().code->code == code);

  const auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
}
}

TEST_CASE("a missing assignment value is reported once, by the parser",
          "[compiler-check][recovery]")
{
  requireOnlyParserReport(R"(export component Broken {
    Rect {
        width:
    }
    height: 4dp
}
)",
                          "syntax.expected-expression");
}

TEST_CASE("a missing right operand is reported once, by the parser",
          "[compiler-check][recovery]")
{
  requireOnlyParserReport(R"(export component Broken {
    Rect {
        width: 1dp +
    }
}
)",
                          "syntax.expected-expression");
}

TEST_CASE("a missing handler expression is reported once, by the parser",
          "[compiler-check][recovery]")
{
  requireOnlyParserReport(R"(export component Broken {
    Toggle {
        onToggled:
    }
}
)",
                          "syntax.expected-expression");
}

TEST_CASE("a missing when condition is reported once, by the parser",
          "[compiler-check][recovery]")
{
  requireOnlyParserReport(R"(export component Broken {
    when {
        Rect {
            width: 1dp
        }
    }
}
)",
                          "syntax.expected-expression");
}

TEST_CASE("a missing initializer value is reported once, by the parser",
          "[compiler-check][recovery]")
{
  requireOnlyParserReport(R"(export component Broken {
    property flag: bool =
    Rect {
        width: 1dp
    }
}
)",
                          "syntax.expected-expression");
}
