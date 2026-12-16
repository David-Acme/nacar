#include "compiler/check/check.hxx"
#include "compiler/syntax/parser.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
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

std::size_t idCount(const CheckOutput& output)
{
  auto count = std::size_t{0};
  for (const auto& element : output.model.elements) {
    if (element.id.length != 0) {
      ++count;
    }
  }
  return count;
}
}

TEST_CASE("an id used twice in one component is a duplicate",
          "[compiler-check][duplicate-id]")
{
  const auto source = std::string_view{R"(export component Card {
    Rect {
        id: box
    }
    Rect {
        id: box
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  const auto& diagnostic = checked->diagnostics.front();
  CHECK(diagnostic.code->code == "check.duplicate-id");
  CHECK(diagnostic.position.line == 6);
  CHECK(diagnostic.position.column == 13);
  CHECK(spanText(source, diagnostic) == "box");
  CHECK(diagnostic.begin == source.rfind("box"));
}

TEST_CASE(
    "an id used again in a nested element of the same component is a duplicate",
    "[compiler-check][duplicate-id]")
{
  const auto source = std::string_view{R"(export component Nest {
    Rect {
        id: box
        Rect {
            id: box
        }
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  const auto& diagnostic = checked->diagnostics.front();
  CHECK(diagnostic.code->code == "check.duplicate-id");
  CHECK(diagnostic.position.line == 5);
  CHECK(diagnostic.position.column == 17);
  CHECK(spanText(source, diagnostic) == "box");
}

TEST_CASE("the same id in two different components is allowed",
          "[compiler-check][duplicate-id]")
{
  const auto checked = checkText(R"(component Badge {
    Rect {
        id: box
    }
}

export component Card {
    Rect {
        id: box
    }
}
)");
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
  CHECK(idCount(*checked) == 2);
}
