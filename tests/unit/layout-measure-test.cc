#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/layout/layout-errors.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/measure.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <string_view>
#include <vector>

using nacar::Align;
using nacar::ChildPlacement;
using nacar::ComputeOptions;
using nacar::Direction;
using nacar::FlexDirection;
using nacar::LayoutTree;
using nacar::Length;
using nacar::MeasureFunction;
using nacar::MeasureMode;
using nacar::MeasureRequest;
using nacar::NodeId;
using nacar::NodeLayout;
using nacar::PositionType;
using nacar::Size;
using nacar::Style;

namespace
{
constexpr float CHARACTER_WIDTH = 10.0F;
constexpr float LINE_HEIGHT = 10.0F;
constexpr std::string_view LOREM =
    "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Sed eleifasd et "
    "tortor ac auctor. Integer at volutpat libero, sed elementum dui interdum "
    "id. Aliquam consectetur massa vel neque aliquet, quis consequat risus "
    "fringilla. Fusce rhoncus ipsum tempor eros aliquam, vel tempus metus "
    "ullamcorper. Nam at nulla sed tellus vestibulum fringilla vel sit amet "
    "ligula. Proin velit lectus, euismod sit amet quam vel ultricies dolor, "
    "vitae finibus lorem ipsum. Pellentesque molestie at mi sit amet dictum. "
    "Donec vehicula lacinia felis sit amet consectetur. Praesent sodales enim "
    "sapien, sed varius ipsum pellentesque vel. Aenean eu mi eu justo "
    "tincidunt finibus vel sit amet ipsum. Sed bibasdum purus vel ipsum "
    "sagittis, quis fermentum dolor lobortis. Etiam vulputate eleifasd lectus "
    "vel varius. Phasellus imperdiet lectus sit amet ipsum egestas, ut "
    "bibasdum ipsum malesuada. Vestibulum ante ipsum primis in faucibus orci "
    "luctus et ultrices posuere cubilia Curae; Sed mollis eros sit amet elit "
    "porttitor, vel venenatis turpis venenatis. Nulla tempus tortor at eros "
    "efficitur, sit amet dapibus ipsum malesuada. Ut at mauris sed nunc "
    "malesuada convallis. Duis id sem vel magna varius eleifasd vel at est. "
    "Donec eget orci a ipsum tempor lobortis. Sed at consectetur ipsum.";

std::vector<std::size_t> wordLengths(std::string_view text)
{
  std::vector<std::size_t> lengths{0};
  for (const char character : text) {
    if (character == ' ') {
      lengths.push_back(0);
    }
    else {
      ++lengths.back();
    }
  }
  if (lengths.back() == 0) {
    lengths.pop_back();
  }
  return lengths;
}

float longestWordWidth(std::string_view text)
{
  std::size_t longest = 0;
  std::size_t current = 0;
  for (const char character : text) {
    current = character == ' ' ? 0 : current + 1;
    longest = std::max(longest, current);
  }
  return static_cast<float>(longest) * CHARACTER_WIDTH;
}

float textHeight(std::string_view text, float measuredWidth)
{
  if (static_cast<float>(text.size()) * CHARACTER_WIDTH <= measuredWidth) {
    return LINE_HEIGHT;
  }
  float lines = 1.0F;
  float currentLineLength = 0.0F;
  for (const auto length : wordLengths(text)) {
    const auto wordWidth = static_cast<float>(length) * CHARACTER_WIDTH;
    if (wordWidth > measuredWidth) {
      if (currentLineLength > 0.0F) {
        lines += 1.0F;
      }
      lines += 1.0F;
      currentLineLength = 0.0F;
    }
    else if (currentLineLength + wordWidth <= measuredWidth) {
      currentLineLength += wordWidth + CHARACTER_WIDTH;
    }
    else {
      lines += 1.0F;
      currentLineLength = wordWidth + CHARACTER_WIDTH;
    }
  }
  return (currentLineLength > 0.0F ? lines : lines - 1.0F) * LINE_HEIGHT;
}

Size intrinsicSize(std::string_view text, const MeasureRequest& request)
{
  const auto natural = static_cast<float>(text.size()) * CHARACTER_WIDTH;
  float width = natural;
  if (request.width.mode == MeasureMode::exactly) {
    width = request.width.points;
  }
  else if (request.width.mode == MeasureMode::atMost) {
    width = std::min(natural, request.width.points);
  }
  float height = textHeight(text, std::max(longestWordWidth(text), width));
  if (request.height.mode == MeasureMode::exactly) {
    height = request.height.points;
  }
  else if (request.height.mode == MeasureMode::atMost) {
    height = std::min(height, request.height.points);
  }
  return Size{.width = width, .height = height};
}

NodeLayout layoutOf(const LayoutTree& tree, NodeId node)
{
  const auto layout = tree.nodeLayout(node);
  REQUIRE(layout.has_value());
  return layout.value();
}
}

TEST_CASE("yoga fixture contains_inner_text_fixed_width from "
          "YGIntrinsicSizeTest matches Yoga",
          "[layout][yoga-fixture][measure]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .alignItems = Align::flexStart,
                                    .width = Length{.value = 2000.0F},
                                    .height = Length{.value = 2000.0F}})
              .has_value());
  REQUIRE(tree.setStyle(child, Style{.flexDirection = FlexDirection::row,
                                     .width = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setMeasure(child,
                          MeasureFunction{
                              .callback =
                                  [](void*, const MeasureRequest& request) {
                                    return intrinsicSize(LOREM, request);
                                  }})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(2000.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(2000.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.height ==
        Catch::Approx(1290.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(2000.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(2000.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.x ==
        Catch::Approx(1900.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.height ==
        Catch::Approx(1290.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture contains_inner_text_no_width_no_height from "
          "YGIntrinsicSizeTest matches Yoga",
          "[layout][yoga-fixture][measure]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .alignItems = Align::flexStart,
                                    .width = Length{.value = 2000.0F},
                                    .height = Length{.value = 2000.0F}})
              .has_value());
  REQUIRE(tree.setStyle(child, Style{.flexDirection = FlexDirection::row})
              .has_value());
  REQUIRE(tree.setMeasure(child,
                          MeasureFunction{
                              .callback =
                                  [](void*, const MeasureRequest& request) {
                                    return intrinsicSize(LOREM, request);
                                  }})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, child).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.width ==
        Catch::Approx(2000.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.height ==
        Catch::Approx(70.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, child).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.width ==
        Catch::Approx(2000.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.height ==
        Catch::Approx(70.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture contains_inner_text_max_width from YGIntrinsicSizeTest "
          "matches Yoga",
          "[layout][yoga-fixture][measure]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .alignItems = Align::flexStart,
                                    .width = Length{.value = 2000.0F},
                                    .height = Length{.value = 2000.0F}})
              .has_value());
  REQUIRE(tree.setStyle(child, Style{.flexDirection = FlexDirection::row,
                                     .maxWidth = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setMeasure(child,
                          MeasureFunction{
                              .callback =
                                  [](void*, const MeasureRequest& request) {
                                    return intrinsicSize(LOREM, request);
                                  }})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, child).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.height ==
        Catch::Approx(1290.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, child).frame.x ==
        Catch::Approx(1900.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.height ==
        Catch::Approx(1290.0).margin(1e-4).epsilon(0));
}

TEST_CASE("measure receives exactly mode for a fixed width",
          "[layout][measure]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 300.0F},
                                    .height = Length{.value = 300.0F}})
              .has_value());
  REQUIRE(tree.setStyle(child, Style{.width = Length{.value = 100.0F}})
              .has_value());
  std::optional<MeasureRequest> seen;
  REQUIRE(
      tree.setMeasure(child,
                      MeasureFunction{
                          .callback =
                              [](void* context, const MeasureRequest& request) {
                                *static_cast<std::optional<MeasureRequest>*>(
                                    context) = request;
                                return Size{.width = 100.0F, .height = 20.0F};
                              },
                          .context = &seen})
          .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());
  REQUIRE(seen.has_value());
  const auto request = seen.value_or(MeasureRequest{});
  CHECK(request.width.mode == MeasureMode::exactly);
  CHECK(request.width.points == Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.height ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
}

TEST_CASE("compute rejects a measure that returns a NaN size",
          "[layout][measure]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(tree.setMeasure(child,
                          MeasureFunction{
                              .callback =
                                  [](void*, const MeasureRequest&) {
                                    return Size{.width = std::numeric_limits<
                                                    float>::quiet_NaN(),
                                                .height = 1.0F};
                                  }})
              .has_value());
  const auto result = tree.compute(ComputeOptions{.root = root});
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::INVALID_MEASURE));
}
