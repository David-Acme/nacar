#include "compiler/check/check-errors.hxx"
#include "compiler/check/check.hxx"
#include "compiler/check/element-catalog.hxx"
#include "compiler/syntax/parser.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>

namespace
{
using nacar::check::BindingKind;
using nacar::check::CheckOutput;
using nacar::check::NO_INDEX;
using nacar::check::SemanticModel;

nacar::Result<CheckOutput> checkText(std::string_view source)
{
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  return nacar::check::check(*parsed);
}

std::string spanText(std::string_view source, nacar::check::Span span)
{
  return std::string{source.substr(span.begin, span.length)};
}

std::uint32_t childNamed(std::string_view source, const SemanticModel& model,
                         std::string_view name)
{
  for (auto index = std::uint32_t{0}; index < model.elements.size(); ++index) {
    const auto& element = model.elements[index];
    if (!element.root && spanText(source, element.typeName) == name) {
      return index;
    }
  }
  return NO_INDEX;
}

std::uint32_t assignmentIndex(const SemanticModel& model)
{
  for (auto index = std::uint32_t{0}; index < model.bindings.size(); ++index) {
    if (model.bindings[index].kind == BindingKind::assignment) {
      return index;
    }
  }
  return NO_INDEX;
}
}

TEST_CASE("an id of the component beats a property of the element",
          "[compiler-check][scope]")
{
  const auto source = std::string_view{R"(export component Sharp {
    Rect {
        id: width
        height: width
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  const auto& diagnostic = checked->diagnostics.front();
  CHECK(diagnostic.code->code == "check.not-a-value");
  CHECK(diagnostic.position.line == 4);
  CHECK(diagnostic.position.column == 17);
  CHECK(diagnostic.begin == source.find("height: width") + 8);
  CHECK(spanText(source, {.begin = diagnostic.begin,
                          .length = diagnostic.length}) == "width");
}

TEST_CASE("without an id of the same name, the element's property is read",
          "[compiler-check][scope]")
{
  const auto source = std::string_view{R"(export component Plain {
    Rect {
        height: width
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
  const auto& model = checked->model;
  const auto binding = assignmentIndex(model);
  REQUIRE(binding != NO_INDEX);
  const auto rect = childNamed(source, model, "Rect");
  REQUIRE(rect != NO_INDEX);
  const auto reads = model.dependenciesOf(binding);
  REQUIRE(reads.size() == 1);
  CHECK(reads[0].element == rect);
  CHECK(reads[0].property == 2);
}

TEST_CASE(
    "an element's own property beats the root's property of the same name",
    "[compiler-check][scope]")
{
  const auto source = std::string_view{R"(component Chip {
    inout property gap: length = 2dp
}

export component Host {
    in property gap: length = 1dp
    Chip {
        width: gap
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
  const auto& model = checked->model;
  const auto binding = assignmentIndex(model);
  REQUIRE(binding != NO_INDEX);
  const auto chip = childNamed(source, model, "Chip");
  REQUIRE(chip != NO_INDEX);
  const auto reads = model.dependenciesOf(binding);
  REQUIRE(reads.size() == 1);
  CHECK(reads[0].element == chip);
  CHECK(reads[0].property == nacar::check::ITEM_PROPERTY_COUNT);
}

TEST_CASE("without an own property, a child reads the root's property",
          "[compiler-check][scope]")
{
  const auto source = std::string_view{R"(component Plain {
}

export component Host {
    in property gap: length = 1dp
    Plain {
        width: gap
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
  const auto& model = checked->model;
  const auto binding = assignmentIndex(model);
  REQUIRE(binding != NO_INDEX);
  const auto reads = model.dependenciesOf(binding);
  REQUIRE(reads.size() == 1);
  CHECK(reads[0].element == model.components[1].root);
  CHECK(reads[0].property == nacar::check::ITEM_PROPERTY_COUNT);
}

TEST_CASE("a root property beats an imported name of the same name",
          "[compiler-check][scope]")
{
  const auto source = std::string_view{R"(import nacar.ui { gap }

export component Spacing {
    in property gap: length = 3dp
    Rect {
        radius: gap
    }
}
)"};
  const auto checked = checkText(source);
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
  const auto& model = checked->model;
  const auto binding = assignmentIndex(model);
  REQUIRE(binding != NO_INDEX);
  const auto reads = model.dependenciesOf(binding);
  REQUIRE(reads.size() == 1);
  CHECK(reads[0].element == model.components[0].root);
  CHECK(reads[0].property == nacar::check::ITEM_PROPERTY_COUNT);
}

TEST_CASE("an imported name with no root property is an unchecked value",
          "[compiler-check][scope]")
{
  const auto checked = checkText(R"(import nacar.ui { gap }

export component Spacing {
    Rect {
        radius: gap
    }
}
)");
  REQUIRE(checked.has_value());
  CHECK(checked->diagnostics.empty());
  const auto binding = assignmentIndex(checked->model);
  REQUIRE(binding != NO_INDEX);
  CHECK(checked->model.dependenciesOf(binding).empty());
}

TEST_CASE(
    "root is an unknown name inside a state and a real name in a component",
    "[compiler-check][scope]")
{
  const auto state = std::string_view{R"(state Session {
    property user: string = "guest"
    property label: string = root.user
}
)"};
  const auto rejected = checkText(state);
  REQUIRE(rejected.has_value());
  REQUIRE(rejected->diagnostics.size() == 1);
  const auto& diagnostic = rejected->diagnostics.front();
  CHECK(diagnostic.code->code == "check.unknown-name");
  CHECK(diagnostic.position.line == 3);
  CHECK(diagnostic.position.column == 30);
  CHECK(diagnostic.begin == state.find("root.user"));
  CHECK(diagnostic.length == 4);

  const auto accepted = checkText(R"(export component Greeter {
    in property user: string = "guest"
    property label: string = root.user
}
)");
  REQUIRE(accepted.has_value());
  CHECK(accepted->diagnostics.empty());
}
