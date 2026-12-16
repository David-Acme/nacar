#include "compiler/check/check.hxx"
#include "compiler/syntax/parser.hxx"

#include <catch2/catch_test_macros.hpp>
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

TEST_CASE("a two-binding cycle is reported once, at the binding that closes it",
          "[compiler-check][cycle]")
{
  const auto source = std::string_view{R"(export component Loop {
    Rect {
        width: height
        height: width
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  const auto& diagnostic = checked->diagnostics.front();
  CHECK(diagnostic.code->code == "check.binding-cycle");
  CHECK(diagnostic.position.line == 4);
  CHECK(diagnostic.position.column == 9);
  CHECK(spanText(source, diagnostic) == "height: width");
  CHECK(diagnostic.detail == "Rect.width -> Rect.height -> Rect.width");
}

TEST_CASE("a three-binding cycle is reported at the binding that closes it",
          "[compiler-check][cycle]")
{
  const auto source = std::string_view{R"(export component Ring {
    Rect {
        width: height
        height: inset
        inset: width
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  const auto& diagnostic = checked->diagnostics.front();
  CHECK(diagnostic.code->code == "check.binding-cycle");
  CHECK(diagnostic.position.line == 5);
  CHECK(diagnostic.position.column == 9);
  CHECK(spanText(source, diagnostic) == "inset: width");
  CHECK(diagnostic.detail ==
        "Rect.width -> Rect.height -> Rect.inset -> Rect.width");
}

TEST_CASE(
    "a cycle through a two-way alias is reported at the binding that closes it",
    "[compiler-check][cycle]")
{
  const auto source = std::string_view{R"(export component Knot {
    property p: length = q
    property q: length = r1.width
    Rect {
        id: r1
        width <=> root.p
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  const auto& diagnostic = checked->diagnostics.front();
  CHECK(diagnostic.code->code == "check.binding-cycle");
  CHECK(diagnostic.position.line == 3);
  CHECK(diagnostic.position.column == 5);
  CHECK(spanText(source, diagnostic) == "property q: length = r1.width");
  CHECK(diagnostic.detail == "Knot.p -> Knot.q -> Knot.p");
}

TEST_CASE("a chain with no back edge is not reported as a cycle",
          "[compiler-check][cycle]")
{
  const auto checked = checkText(R"(export component Chain {
    Rect {
        width: height
        height: 4dp
    }
}
)");
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
}

TEST_CASE(
    "a cycle entered from a binding outside it is reported as the cycle alone",
    "[compiler-check][cycle]")
{
  const auto source = std::string_view{R"(export component Tail {
    Rect {
        x: width
        width: height
        height: width
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  const auto& diagnostic = checked->diagnostics.front();
  CHECK(diagnostic.code->code == "check.binding-cycle");
  CHECK(diagnostic.position.line == 5);
  CHECK(diagnostic.position.column == 9);
  CHECK(spanText(source, diagnostic) == "height: width");
  CHECK(diagnostic.detail == "Rect.width -> Rect.height -> Rect.width");
}
