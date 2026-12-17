#include "compiler/check/check-errors.hxx"
#include "compiler/check/check.hxx"
#include "compiler/syntax/parser.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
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

bool hasCode(const CheckOutput& checked, const nacar::ErrorDefinition& code)
{
  for (const auto& diagnostic : checked.diagnostics) {
    if (diagnostic.code == &code) {
      return true;
    }
  }
  return false;
}
}

TEST_CASE("a read of an unset width is reported, at the binding that reads it",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(export component Sized {
    Rect {
        id: track
        inset: 0
    }
    Rect {
        x: track.width
    }
}
)");
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  const auto& diagnostic = checked->diagnostics.front();
  CHECK(diagnostic.code == &nacar::check_errors::UNSET_GEOMETRY_READ);
  CHECK(diagnostic.position.line == 7);
  CHECK(diagnostic.detail == "track.width");
}

TEST_CASE("an explicit width and height can be read by a sibling",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(export component Sized {
    Rect {
        id: track
        width: 10dp
        height: 5dp
    }
    Rect {
        width: track.width
        height: track.height
    }
}
)");
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
}

TEST_CASE("inset is a geometry property, so an unset inset is reported",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(export component Sized {
    Rect {
        id: track
        x: 4dp
    }
    Rect {
        width: track.inset
    }
}
)");
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  CHECK(checked->diagnostics.front().code ==
        &nacar::check_errors::UNSET_GEOMETRY_READ);
  CHECK(checked->diagnostics.front().detail == "track.inset");
}

TEST_CASE("a child that reads an unset root width is reported",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(export component Sized {
    Rect {
        height: root.width
    }
}
)");
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  CHECK(checked->diagnostics.front().code ==
        &nacar::check_errors::UNSET_GEOMETRY_READ);
  CHECK(checked->diagnostics.front().detail == "Sized.width");
}

TEST_CASE("an unqualified width reads the element's own property, which is "
          "reported when unset",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(export component Sized {
    Rect {
        height: width
    }
}
)");
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  CHECK(checked->diagnostics.front().detail == "Rect.width");
}

TEST_CASE("one binding that reads several unset properties gets one diagnostic "
          "that names each of them",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(export component Sized {
    Rect {
        id: track
        inset: 0
    }
    Rect {
        x: track.width + track.height
    }
}
)");
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  CHECK(checked->diagnostics.front().detail == "track.width, track.height");
}

TEST_CASE("a two-way binding makes both of its sides explicit",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(export component Sized {
    Rect {
        id: first
        x: 4dp
    }
    Rect {
        id: second
        width <=> first.width
        x: second.width
    }
    Rect {
        height: first.width
        y: first.height
    }
}
)");
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  CHECK(checked->diagnostics.front().detail == "first.height");
}

TEST_CASE("a read of a declared property is not a geometry read",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(export component Sized {
    in property amount: length = 3dp
    Rect {
        width: root.amount
    }
}
)");
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
}

TEST_CASE("the unset geometry read has its own stable code",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(export component Sized {
    Rect {
        x: width
    }
}
)");
  REQUIRE(checked.has_value());
  CHECK(hasCode(*checked, nacar::check_errors::UNSET_GEOMETRY_READ));
  REQUIRE(checked->diagnostics.size() == 1);
  CHECK(checked->diagnostics.front().code->code == "check.unset-geometry-read");
}

TEST_CASE("a read of an instance's width that its component's declaration "
          "binds is accepted",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(component Card {
    width: 10dp
    Rect {
        inset: 0
    }
}

export component Sized {
    Card {
        id: card
    }
    Rect {
        x: card.width
    }
}
)");
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
}

TEST_CASE("a state field read is not geometry, so an unwritten field is "
          "accepted",
          "[compiler-check][geometry]")
{
  const auto checked = checkText(R"(state Counter {
    property a: length
    property b: length = a + 1dp
}
)");
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
}
