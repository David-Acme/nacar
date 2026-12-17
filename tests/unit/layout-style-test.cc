#include "layout/yoga-style.hxx"

#include <array>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/layout/layout-errors.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <string_view>
#include <vector>
#include <yoga/YGEnums.h>
#include <yoga/YGNode.h>
#include <yoga/YGNodeStyle.h>
#include <yoga/YGValue.h>

using nacar::Align;
using nacar::AUTOMATIC_LENGTH;
using nacar::ComputeOptions;
using nacar::Direction;
using nacar::Display;
using nacar::Edges;
using nacar::FlexDirection;
using nacar::Gap;
using nacar::Justify;
using nacar::LayoutTree;
using nacar::Length;
using nacar::LengthUnit;
using nacar::Overflow;
using nacar::PositionType;
using nacar::Style;
using nacar::Wrap;

namespace
{
template <typename Value>
concept HasMargin = requires(Value value) { value.margin; };

static_assert(!HasMargin<Style>);

constexpr float NOT_A_NUMBER = std::numeric_limits<float>::quiet_NaN();

template <typename Enum>
Enum outOfRange(std::uint8_t raw)
{
  return std::bit_cast<Enum>(raw);
}

struct FieldRule
{
  std::string_view field;
  const nacar::ErrorDefinition* rule = nullptr;
};

bool reports(const nacar::Error& error, const FieldRule& expected)
{
  for (const auto& entry : error.fields) {
    if (entry.field == expected.field && entry.rule == expected.rule) {
      return true;
    }
  }
  return false;
}

nacar::Error rejectedStyle(const Style& style)
{
  LayoutTree tree;
  const auto node = tree.createNode();
  const auto result = tree.setStyle(node, style);
  return result.has_value() ? nacar::Error{} : result.error();
}

nacar::Error rejectedOptions(ComputeOptions options)
{
  LayoutTree tree;
  options.root = tree.createNode();
  const auto result = tree.compute(options);
  return result.has_value() ? nacar::Error{} : result.error();
}

Style storedStyle(const Style& style)
{
  LayoutTree tree;
  const auto node = tree.createNode();
  REQUIRE(tree.setStyle(node, style).has_value());
  const auto read = tree.style(node);
  REQUIRE(read.has_value());
  return *read;
}

bool hasDefaultMargins(YGNodeRef root)
{
  constexpr auto EDGES =
      std::to_array<YGEdge>({YGEdgeLeft, YGEdgeTop, YGEdgeRight, YGEdgeBottom,
                             YGEdgeStart, YGEdgeEnd});
  auto pending = std::vector<YGNodeRef>{root};
  while (!pending.empty()) {
    const auto node = pending.back();
    pending.pop_back();
    for (const auto edge : EDGES) {
      if (YGNodeStyleGetMargin(node, edge).unit != YGUnitUndefined) {
        return false;
      }
    }
    for (auto index = std::size_t{0}; index < YGNodeGetChildCount(node);
         ++index) {
      pending.push_back(YGNodeGetChild(node, index));
    }
  }
  return true;
}
}

TEST_CASE("style rejects a negative width naming the field", "[layout][errors]")
{
  const auto error = rejectedStyle(Style{.width = Length{.value = -1.0F}});

  CHECK(nacar::is(error, nacar::layout_errors::INVALID_STYLE));
  CHECK(reports(error, FieldRule{.field = "width",
                                 .rule = &nacar::layout_errors::NEGATIVE}));
}

TEST_CASE("style rejects a non-finite flex grow", "[layout][errors]")
{
  const auto error = rejectedStyle(Style{.flexGrow = NOT_A_NUMBER});

  CHECK(nacar::is(error, nacar::layout_errors::INVALID_STYLE));
  CHECK(reports(error, FieldRule{.field = "flexGrow",
                                 .rule = &nacar::layout_errors::NOT_FINITE}));
}

TEST_CASE("style rejects a negative flex shrink", "[layout][errors]")
{
  const auto error = rejectedStyle(Style{.flexShrink = -1.0F});

  CHECK(reports(error, FieldRule{.field = "flexShrink",
                                 .rule = &nacar::layout_errors::NEGATIVE}));
}

TEST_CASE("style rejects a non-positive aspect ratio", "[layout][errors]")
{
  const auto zero = rejectedStyle(Style{.aspectRatio = 0.0F});
  const auto notFinite = rejectedStyle(Style{.aspectRatio = NOT_A_NUMBER});

  CHECK(reports(zero, FieldRule{.field = "aspectRatio",
                                .rule = &nacar::layout_errors::NOT_POSITIVE}));
  CHECK(
      reports(notFinite, FieldRule{.field = "aspectRatio",
                                   .rule = &nacar::layout_errors::NOT_FINITE}));
}

TEST_CASE("style rejects automatic padding and gap", "[layout][errors]")
{
  const auto padding =
      rejectedStyle(Style{.padding = Edges<Length>{.left = AUTOMATIC_LENGTH}});
  const auto gap = rejectedStyle(Style{.gap = Gap{.row = AUTOMATIC_LENGTH}});

  CHECK(reports(padding,
                FieldRule{.field = "padding.left",
                          .rule = &nacar::layout_errors::UNSUPPORTED_UNIT}));
  CHECK(
      reports(gap, FieldRule{.field = "gap.row",
                             .rule = &nacar::layout_errors::UNSUPPORTED_UNIT}));
}

TEST_CASE("style rejects a non-finite border width", "[layout][errors]")
{
  const auto error =
      rejectedStyle(Style{.border = Edges<float>{.top = NOT_A_NUMBER}});

  CHECK(reports(error, FieldRule{.field = "border.top",
                                 .rule = &nacar::layout_errors::NOT_FINITE}));
}

TEST_CASE("style accepts negative insets", "[layout][errors]")
{
  LayoutTree tree;
  const auto node = tree.createNode();
  const auto result =
      tree.setStyle(node, Style{.inset = Edges<Length>{
                                    .left = Length{.value = -5.0F}}});

  CHECK(result.has_value());
}

TEST_CASE("every node of a computed Yoga tree keeps Yoga's default margin",
          "[layout][style]")
{
  const auto root = YGNodeNew();
  const auto child = YGNodeNew();
  const auto leaf = YGNodeNew();
  YGNodeInsertChild(root, child, 0);
  YGNodeInsertChild(child, leaf, 0);
  nacar::layout_detail::applyStyle(
      root, Style{.flexDirection = FlexDirection::row,
                  .width = Length{.value = 100.0F},
                  .height = Length{.value = 50.0F},
                  .padding = Edges<Length>{.left = Length{.value = 4.0F},
                                           .start = Length{.value = 6.0F}},
                  .gap = Gap{.row = Length{.value = 2.0F},
                             .column = Length{.value = 3.0F}}});
  nacar::layout_detail::applyStyle(
      child,
      Style{.positionType = PositionType::relative,
            .inset = Edges<Length>{.start = Length{.value = 5.0F}},
            .alignSelf = Align::center,
            .flexGrow = 1.0F,
            .width = Length{.unit = LengthUnit::percent, .value = 50.0F}});
  nacar::layout_detail::applyStyle(leaf, Style{.width = Length{.value = 10.0F},
                                               .aspectRatio = 2.0F});
  YGNodeCalculateLayout(root, YGUndefined, YGUndefined, YGDirectionLTR);

  CHECK(hasDefaultMargins(root));
  YGNodeFreeRecursive(root);
}

TEST_CASE("style accepts unset start and end edges", "[layout][errors]")
{
  LayoutTree tree;
  const auto node = tree.createNode();

  CHECK(tree.setStyle(node,
                      Style{.padding =
                                Edges<Length>{.start = Length{.value = 4.0F}}})
            .has_value());
  CHECK(tree.setStyle(node, Style{}).has_value());
}

TEST_CASE("style rejects an automatic length that carries a value",
          "[layout][errors]")
{
  const auto width = rejectedStyle(
      Style{.width = Length{.unit = LengthUnit::automatic, .value = 5.0F}});

  CHECK(reports(width,
                FieldRule{.field = "width",
                          .rule = &nacar::layout_errors::UNSUPPORTED_VALUE}));
}

TEST_CASE("style rejects a negative padding start", "[layout][errors]")
{
  const auto error = rejectedStyle(
      Style{.padding = Edges<Length>{.start = Length{.value = -2.0F}}});

  CHECK(reports(error, FieldRule{.field = "padding.start",
                                 .rule = &nacar::layout_errors::NEGATIVE}));
}

TEST_CASE("style rejects baseline for align content", "[layout][errors]")
{
  const auto error = rejectedStyle(Style{.alignContent = Align::baseline});

  CHECK(reports(error,
                FieldRule{.field = "alignContent",
                          .rule = &nacar::layout_errors::UNSUPPORTED_VALUE}));
}

TEST_CASE("style rejects automatic align items and space distribution for "
          "align items",
          "[layout][errors]")
{
  const auto automatic = rejectedStyle(Style{.alignItems = Align::automatic});
  const auto spaced = rejectedStyle(Style{.alignItems = Align::spaceBetween});

  CHECK(reports(automatic,
                FieldRule{.field = "alignItems",
                          .rule = &nacar::layout_errors::UNSUPPORTED_VALUE}));
  CHECK(reports(spaced,
                FieldRule{.field = "alignItems",
                          .rule = &nacar::layout_errors::UNSUPPORTED_VALUE}));
}

TEST_CASE("style rejects space distribution for align self and accepts it for "
          "align content",
          "[layout][errors]")
{
  const auto self = rejectedStyle(Style{.alignSelf = Align::spaceAround});
  LayoutTree tree;
  const auto node = tree.createNode();

  CHECK(reports(self,
                FieldRule{.field = "alignSelf",
                          .rule = &nacar::layout_errors::UNSUPPORTED_VALUE}));
  CHECK(tree.setStyle(node, Style{.alignContent = Align::spaceAround})
            .has_value());
}

TEST_CASE("style rejects unknown enum values naming the field",
          "[layout][errors]")
{
  CHECK(reports(rejectedStyle(Style{.display = outOfRange<Display>(2)}),
                FieldRule{.field = "display",
                          .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
  CHECK(
      reports(rejectedStyle(Style{.positionType = outOfRange<PositionType>(3)}),
              FieldRule{.field = "positionType",
                        .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
  CHECK(reports(rejectedStyle(
                    Style{.flexDirection = outOfRange<FlexDirection>(9)}),
                FieldRule{.field = "flexDirection",
                          .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
  CHECK(reports(rejectedStyle(Style{.wrap = outOfRange<Wrap>(9)}),
                FieldRule{.field = "wrap",
                          .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
  CHECK(reports(rejectedStyle(Style{.justifyContent = outOfRange<Justify>(9)}),
                FieldRule{.field = "justifyContent",
                          .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
  CHECK(reports(rejectedStyle(Style{.alignItems = outOfRange<Align>(20)}),
                FieldRule{.field = "alignItems",
                          .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
  CHECK(reports(rejectedStyle(Style{.alignSelf = outOfRange<Align>(9)}),
                FieldRule{.field = "alignSelf",
                          .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
  CHECK(reports(rejectedStyle(Style{.alignContent = outOfRange<Align>(9)}),
                FieldRule{.field = "alignContent",
                          .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
  CHECK(reports(rejectedStyle(Style{.overflow = outOfRange<Overflow>(3)}),
                FieldRule{.field = "overflow",
                          .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
  CHECK(reports(rejectedStyle(Style{.direction = outOfRange<Direction>(3)}),
                FieldRule{.field = "direction",
                          .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
  CHECK(reports(rejectedStyle(
                    Style{.width = Length{.unit = outOfRange<LengthUnit>(9)}}),
                FieldRule{.field = "width",
                          .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
}

TEST_CASE("style reports every invalid field in one error", "[layout][errors]")
{
  const auto error = rejectedStyle(Style{.flexGrow = NOT_A_NUMBER,
                                         .width = Length{.value = -1.0F},
                                         .height = Length{.value = -1.0F}});

  CHECK(error.fields.size() == 3);
  CHECK(reports(error, FieldRule{.field = "width",
                                 .rule = &nacar::layout_errors::NEGATIVE}));
  CHECK(reports(error, FieldRule{.field = "height",
                                 .rule = &nacar::layout_errors::NEGATIVE}));
  CHECK(reports(error, FieldRule{.field = "flexGrow",
                                 .rule = &nacar::layout_errors::NOT_FINITE}));
}

TEST_CASE("compute rejects an inherited direction", "[layout][errors]")
{
  const auto error =
      rejectedOptions(ComputeOptions{.direction = Direction::inherit});

  CHECK(nacar::is(error, nacar::layout_errors::INVALID_OPTIONS));
  CHECK(reports(error,
                FieldRule{.field = "direction",
                          .rule = &nacar::layout_errors::UNSUPPORTED_VALUE}));
}

TEST_CASE("compute rejects an unknown direction", "[layout][errors]")
{
  const auto error =
      rejectedOptions(ComputeOptions{.direction = outOfRange<Direction>(7)});

  CHECK(
      reports(error, FieldRule{.field = "direction",
                               .rule = &nacar::layout_errors::UNKNOWN_VALUE}));
}

TEST_CASE("compute rejects a non-positive point scale", "[layout][errors]")
{
  const auto zero = rejectedOptions(ComputeOptions{.pointScale = 0.0F});
  const auto notFinite =
      rejectedOptions(ComputeOptions{.pointScale = NOT_A_NUMBER});

  CHECK(nacar::is(zero, nacar::layout_errors::INVALID_OPTIONS));
  CHECK(reports(zero, FieldRule{.field = "pointScale",
                                .rule = &nacar::layout_errors::NOT_POSITIVE}));
  CHECK(
      reports(notFinite, FieldRule{.field = "pointScale",
                                   .rule = &nacar::layout_errors::NOT_FINITE}));
}

TEST_CASE("compute rejects negative and non-finite available sizes",
          "[layout][errors]")
{
  const auto negative =
      rejectedOptions(ComputeOptions{.availableWidth = -1.0F});
  const auto notFinite =
      rejectedOptions(ComputeOptions{.availableHeight = NOT_A_NUMBER});

  CHECK(reports(negative, FieldRule{.field = "availableWidth",
                                    .rule = &nacar::layout_errors::NEGATIVE}));
  CHECK(
      reports(notFinite, FieldRule{.field = "availableHeight",
                                   .rule = &nacar::layout_errors::NOT_FINITE}));
}

TEST_CASE("compute accepts absent available sizes", "[layout][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();

  CHECK(tree.compute(ComputeOptions{.root = root}).has_value());
}

TEST_CASE("layout error catalog exposes stable codes", "[layout][errors]")
{
  using namespace nacar::layout_errors;

  CHECK(std::string_view{INVALID_STYLE.code} == "layout.invalid-style");
  CHECK(std::string_view{INVALID_OPTIONS.code} == "layout.invalid-options");
  CHECK(std::string_view{INVALID_NODE.code} == "layout.invalid-node");
  CHECK(std::string_view{CYCLE.code} == "layout.cycle");
  CHECK(std::string_view{ALREADY_ATTACHED.code} == "layout.already-attached");
  CHECK(std::string_view{NOT_CHILD.code} == "layout.not-child");
  CHECK(std::string_view{INDEX_OUT_OF_RANGE.code} ==
        "layout.index-out-of-range");
  CHECK(std::string_view{MEASURED_HAS_CHILDREN.code} ==
        "layout.measured-has-children");
  CHECK(std::string_view{NOT_MEASURED.code} == "layout.not-measured");
  CHECK(std::string_view{NOT_ROOT.code} == "layout.not-root");
  CHECK(std::string_view{INVALID_MEASURE.code} == "layout.invalid-measure");
  CHECK(std::string_view{NOT_FINITE.code} == "layout.not-finite");
  CHECK(std::string_view{NEGATIVE.code} == "layout.negative");
  CHECK(std::string_view{NOT_POSITIVE.code} == "layout.not-positive");
  CHECK(std::string_view{UNSUPPORTED_UNIT.code} == "layout.unsupported-unit");
  CHECK(std::string_view{UNSUPPORTED_VALUE.code} == "layout.unsupported-value");
  CHECK(std::string_view{UNKNOWN_VALUE.code} == "layout.unknown-value");
}

TEST_CASE("style rejects an infinite flex grow", "[layout][errors]")
{
  const auto error =
      rejectedStyle(Style{.flexGrow = std::numeric_limits<float>::infinity()});

  CHECK(reports(error, FieldRule{.field = "flexGrow",
                                 .rule = &nacar::layout_errors::NOT_FINITE}));
}

TEST_CASE("style rejects an infinite aspect ratio", "[layout][errors]")
{
  const auto error = rejectedStyle(
      Style{.aspectRatio = std::numeric_limits<float>::infinity()});

  CHECK(reports(error, FieldRule{.field = "aspectRatio",
                                 .rule = &nacar::layout_errors::NOT_FINITE}));
}

TEST_CASE("style rejects a negative flex grow", "[layout][errors]")
{
  const auto error = rejectedStyle(Style{.flexGrow = -1.0F});

  CHECK(reports(error, FieldRule{.field = "flexGrow",
                                 .rule = &nacar::layout_errors::NEGATIVE}));
}

TEST_CASE("style rejects a negative left border width", "[layout][errors]")
{
  const auto error =
      rejectedStyle(Style{.border = Edges<float>{.left = -1.0F}});

  CHECK(reports(error, FieldRule{.field = "border.left",
                                 .rule = &nacar::layout_errors::NEGATIVE}));
}

TEST_CASE("style rejects a non-finite border width at the end edge",
          "[layout][errors]")
{
  const auto error =
      rejectedStyle(Style{.border = Edges<float>{.end = NOT_A_NUMBER}});

  CHECK(reports(error, FieldRule{.field = "border.end",
                                 .rule = &nacar::layout_errors::NOT_FINITE}));
}

TEST_CASE("style rejects a negative padding end", "[layout][errors]")
{
  const auto error = rejectedStyle(
      Style{.padding = Edges<Length>{.end = Length{.value = -1.0F}}});

  CHECK(reports(error, FieldRule{.field = "padding.end",
                                 .rule = &nacar::layout_errors::NEGATIVE}));
}

TEST_CASE("style rejects an automatic gap column", "[layout][errors]")
{
  const auto error =
      rejectedStyle(Style{.gap = Gap{.column = AUTOMATIC_LENGTH}});

  CHECK(reports(error,
                FieldRule{.field = "gap.column",
                          .rule = &nacar::layout_errors::UNSUPPORTED_UNIT}));
}

TEST_CASE("style names minHeight when minHeight is negative",
          "[layout][errors]")
{
  const auto error = rejectedStyle(Style{.minHeight = Length{.value = -1.0F}});

  CHECK(reports(error, FieldRule{.field = "minHeight",
                                 .rule = &nacar::layout_errors::NEGATIVE}));
}

TEST_CASE("every enumerator of each style field reads back after setStyle",
          "[layout][style]")
{
  for (const auto value : std::array{Display::flex, Display::none}) {
    CHECK(storedStyle(Style{.display = value}).display == value);
  }
  for (const auto value :
       std::array{PositionType::relative, PositionType::absolute}) {
    CHECK(storedStyle(Style{.positionType = value}).positionType == value);
  }
  for (const auto value :
       std::array{FlexDirection::column, FlexDirection::columnReverse,
                  FlexDirection::row, FlexDirection::rowReverse}) {
    CHECK(storedStyle(Style{.flexDirection = value}).flexDirection == value);
  }
  for (const auto value :
       std::array{Wrap::noWrap, Wrap::wrap, Wrap::wrapReverse}) {
    CHECK(storedStyle(Style{.wrap = value}).wrap == value);
  }
  for (const auto value :
       std::array{Justify::flexStart, Justify::center, Justify::flexEnd,
                  Justify::spaceBetween, Justify::spaceAround,
                  Justify::spaceEvenly}) {
    CHECK(storedStyle(Style{.justifyContent = value}).justifyContent == value);
  }
  for (const auto value :
       std::array{Align::flexStart, Align::center, Align::flexEnd,
                  Align::stretch, Align::baseline}) {
    CHECK(storedStyle(Style{.alignItems = value}).alignItems == value);
  }
  for (const auto value :
       std::array{Align::automatic, Align::flexStart, Align::center,
                  Align::flexEnd, Align::stretch, Align::baseline}) {
    CHECK(storedStyle(Style{.alignSelf = value}).alignSelf == value);
  }
  for (const auto value :
       std::array{Align::flexStart, Align::center, Align::flexEnd,
                  Align::stretch, Align::spaceBetween, Align::spaceAround,
                  Align::spaceEvenly}) {
    CHECK(storedStyle(Style{.alignContent = value}).alignContent == value);
  }
  for (const auto value :
       std::array{Overflow::visible, Overflow::hidden, Overflow::scroll}) {
    CHECK(storedStyle(Style{.overflow = value}).overflow == value);
  }
  for (const auto value :
       std::array{Direction::inherit, Direction::ltr, Direction::rtl}) {
    CHECK(storedStyle(Style{.direction = value}).direction == value);
  }
}
