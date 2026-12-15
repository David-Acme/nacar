#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>

using nacar::Align;
using nacar::AUTOMATIC_LENGTH;
using nacar::ChildPlacement;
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
using nacar::NodeId;
using nacar::NodeLayout;
using nacar::Overflow;
using nacar::PositionType;
using nacar::Style;
using nacar::Wrap;

namespace
{
NodeLayout layoutOf(const LayoutTree& tree, NodeId node)
{
  const auto layout = tree.nodeLayout(node);
  REQUIRE(layout.has_value());
  return layout.value();
}
}

TEST_CASE(
    "yoga fixture flex_basis_flex_grow_column from YGFlexTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.flexGrow = 1.0F,
                                          .flexBasis = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.flexGrow = 1.0F}).has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture flex_shrink_flex_grow_row from YGFlexTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .width = Length{.value = 500.0F},
                                    .height = Length{.value = 500.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.flexShrink = 1.0F,
                                          .width = Length{.value = 500.0F},
                                          .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.flexShrink = 1.0F,
                                          .width = Length{.value = 500.0F},
                                          .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(250.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(250.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(250.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(250.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(250.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(250.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture flex_grow_less_than_factor_one from YGFlexTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 200.0F},
                                    .height = Length{.value = 500.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.flexGrow = 0.2F,
                                          .flexBasis = Length{.value = 40.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.flexGrow = 0.2F}).has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.flexGrow = 0.4F}).has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(132.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(132.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(92.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(224.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(184.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(132.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(132.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(92.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(224.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(184.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture flex_shrink_to_zero from YGFlexTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .height = Length{.value = 75.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.flexShrink = 1.0F,
                                          .width = Length{.value = 50.0F},
                                          .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture wrap_column from YGFlexWrapTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  const auto rootChild3 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild3, .index = 3})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .wrap = Wrap::wrap,
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 30.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 30.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 30.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild3, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 30.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture wrap_row_align_items_center from YGFlexWrapTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  const auto rootChild3 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild3, .index = 3})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .wrap = Wrap::wrap,
                                    .alignItems = Align::center,
                                    .width = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 20.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 30.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild3, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 30.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(5.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(70.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(5.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(70.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture wrap_reverse_row_align_content_center from "
          "YGFlexWrapTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  const auto rootChild3 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild3, .index = 3})
          .has_value());
  const auto rootChild4 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild4, .index = 4})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .wrap = Wrap::wrapReverse,
                                    .alignContent = Align::center,
                                    .width = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 20.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 30.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild3, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 40.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild4, Style{.width = Length{.value = 30.0F},
                                          .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(80.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(70.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.x ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(80.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(70.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(70.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(70.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture wrap_with_min_cross_axis from YGFlexWrapTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .wrap = Wrap::wrap,
                                    .width = Length{.value = 500.0F},
                                    .minHeight = Length{.value = 500.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 400.0F},
                                          .height = Length{.value = 200.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 400.0F},
                                          .height = Length{.value = 200.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(400.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(400.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(400.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(400.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture flex_direction_column from YGFlexDirectionTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture flex_direction_row_reverse_margin_start from "
          "YGFlexDirectionTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::rowReverse,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F},
                                    .margin =
                                        Edges<Length>{
                                            .start = Length{.value = 100.0F}}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(80.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(70.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture flex_direction_column_reverse_padding_top from "
          "YGFlexDirectionTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(
      tree.setStyle(root,
                    Style{.positionType = PositionType::absolute,
                          .flexDirection = FlexDirection::columnReverse,
                          .width = Length{.value = 100.0F},
                          .height = Length{.value = 100.0F},
                          .padding =
                              Edges<Length>{.top = Length{.value = 100.0F}}})
          .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture flex_direction_row_reverse_border_end from "
          "YGFlexDirectionTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::rowReverse,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F},
                                    .border = Edges<float>{.end = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(-10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(-20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(-30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(110.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(120.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture align_items_center from YGAlignItemsTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .alignItems = Align::center,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 10.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture align_items_flex_end from YGAlignItemsTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .alignItems = Align::flexEnd,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 10.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture align_stretch_with_row_reverse from YGAlignItemsTest "
          "matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .wrap = Wrap::wrap,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 75.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.width = Length{.value = 50.0F},
                          .height = Length{.value = 50.0F},
                          .margin =
                              Edges<Length>{.left = Length{.value = 3.0F},
                                            .right = Length{.value = 5.0F}}})
          .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(3.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(58.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(-8.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture align_self_center from YGAlignSelfTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.alignSelf = Align::center,
                                          .width = Length{.value = 10.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture align_self_flex_end_override_flex_start from "
          "YGAlignSelfTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .alignItems = Align::flexStart,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.alignSelf = Align::flexEnd,
                                          .width = Length{.value = 10.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture align_content_center_wrap from YGAlignContentTest "
          "matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  const auto rootChild3 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild3, .index = 3})
          .has_value());
  const auto rootChild4 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild4, .index = 4})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .wrap = Wrap::wrap,
                                    .alignContent = Align::center,
                                    .width = Length{.value = 140.0F},
                                    .height = Length{.value = 120.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild3, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild4, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(140.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(120.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(55.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(55.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.y ==
        Catch::Approx(65.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(140.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(120.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(55.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(55.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.y ==
        Catch::Approx(65.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture align_content_space_between_wrap from "
          "YGAlignContentTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  const auto rootChild3 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild3, .index = 3})
          .has_value());
  const auto rootChild4 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild4, .index = 4})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .wrap = Wrap::wrap,
                                    .alignContent = Align::spaceBetween,
                                    .width = Length{.value = 140.0F},
                                    .height = Length{.value = 120.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild3, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild4, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(140.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(120.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(55.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(55.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.y ==
        Catch::Approx(110.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(140.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(120.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(55.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(55.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.y ==
        Catch::Approx(110.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture justify_content_row_space_between from "
          "YGJustifyContentTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .justifyContent = Justify::spaceBetween,
                                    .width = Length{.value = 102.0F},
                                    .height = Length{.value = 102.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(46.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(92.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(92.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(46.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture justify_content_column_space_evenly from "
          "YGJustifyContentTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .justifyContent = Justify::spaceEvenly,
                                    .width = Length{.value = 102.0F},
                                    .height = Length{.value = 102.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(18.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(46.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(74.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(18.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(46.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(74.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(102.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture justify_content_flex_start_row_reverse from "
          "YGJustifyContentTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::rowReverse,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 20.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 20.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 20.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(80.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture auto_width from YGAutoTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .width = AUTOMATIC_LENGTH,
                                    .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(150.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(150.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture auto_position from YGAutoTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 50.0F},
                                    .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.inset = Edges<Length>{.left = AUTOMATIC_LENGTH,
                                                 .top = AUTOMATIC_LENGTH,
                                                 .right = AUTOMATIC_LENGTH,
                                                 .bottom = AUTOMATIC_LENGTH},
                          .width = Length{.value = 25.0F},
                          .height = Length{.value = 25.0F}})
          .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture auto_margin from YGAutoTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 50.0F},
                                    .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.width = Length{.value = 25.0F},
                          .height = Length{.value = 25.0F},
                          .margin = Edges<Length>{.left = AUTOMATIC_LENGTH}})
          .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture border_container_match_child from YGBorderTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .border = Edges<float>{.left = 10.0F,
                                                           .top = 10.0F,
                                                           .right = 10.0F,
                                                           .bottom = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 10.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture border_center_child from YGBorderTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .justifyContent = Justify::center,
                                    .alignItems = Align::center,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F},
                                    .border = Edges<float>{.bottom = 20.0F,
                                                           .start = 10.0F,
                                                           .end = 20.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 10.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(35.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(35.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture display_none from YGDisplayTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.flexGrow = 1.0F}).has_value());
  REQUIRE(tree.setStyle(rootChild1,
                        Style{.display = Display::none, .flexGrow = 1.0F})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture display_none_with_position_absolute from YGDisplayTest "
          "matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0, Style{.display = Display::none,
                                      .positionType = PositionType::absolute,
                                      .width = Length{.value = 100.0F},
                                      .height = Length{.value = 100.0F}})
          .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture column_gap_flexible from YGGapTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(
      tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                .flexDirection = FlexDirection::row,
                                .width = Length{.value = 80.0F},
                                .height = Length{.value = 100.0F},
                                .gap = Gap{.row = Length{.value = 20.0F},
                                           .column = Length{.value = 10.0F}}})
          .has_value());
  REQUIRE(tree.setStyle(rootChild0,
                        Style{.flexGrow = 1.0F,
                              .flexShrink = 1.0F,
                              .flexBasis = Length{.unit = LengthUnit::percent,
                                                  .value = 0.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1,
                        Style{.flexGrow = 1.0F,
                              .flexShrink = 1.0F,
                              .flexBasis = Length{.unit = LengthUnit::percent,
                                                  .value = 0.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2,
                        Style{.flexGrow = 1.0F,
                              .flexShrink = 1.0F,
                              .flexBasis = Length{.unit = LengthUnit::percent,
                                                  .value = 0.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(80.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(80.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture row_gap_percent_wrapping from YGGapTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  const auto rootChild3 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild3, .index = 3})
          .has_value());
  const auto rootChild4 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild4, .index = 4})
          .has_value());
  REQUIRE(
      tree.setStyle(root,
                    Style{.positionType = PositionType::absolute,
                          .flexDirection = FlexDirection::row,
                          .wrap = Wrap::wrap,
                          .width = Length{.value = 300.0F},
                          .height = Length{.value = 700.0F},
                          .padding =
                              Edges<Length>{.left = Length{.value = 10.0F},
                                            .top = Length{.value = 10.0F},
                                            .right = Length{.value = 10.0F},
                                            .bottom = Length{.value = 10.0F}},
                          .gap =
                              Gap{.row = Length{.unit = LengthUnit::percent,
                                                .value = 10.0F},
                                  .column = Length{.unit = LengthUnit::percent,
                                                   .value = 10.0F}}})
          .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 100.0F},
                                          .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 100.0F},
                                          .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 100.0F},
                                          .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild3, Style{.width = Length{.value = 100.0F},
                                          .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild4, Style{.width = Length{.value = 100.0F},
                                          .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(300.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(700.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(138.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(178.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(138.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(178.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.y ==
        Catch::Approx(346.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(300.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(700.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(190.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(62.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(190.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(178.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(62.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(178.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.x ==
        Catch::Approx(190.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.y ==
        Catch::Approx(346.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture column_gap_justify_space_around from YGGapTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(
      tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                .flexDirection = FlexDirection::row,
                                .justifyContent = Justify::spaceAround,
                                .width = Length{.value = 100.0F},
                                .height = Length{.value = 100.0F},
                                .gap = Gap{.column = Length{.value = 10.0F}}})
          .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 20.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 20.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.width = Length{.value = 20.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(3.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(77.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(77.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(3.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture margin_start from YGMarginTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.width = Length{.value = 10.0F},
                          .margin =
                              Edges<Length>{.start = Length{.value = 10.0F}}})
          .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(80.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture margin_auto_top_and_bottom_stretch from YGMarginTest "
          "matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 200.0F},
                                    .height = Length{.value = 200.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.width = Length{.value = 50.0F},
                          .height = Length{.value = 50.0F},
                          .margin = Edges<Length>{.top = AUTOMATIC_LENGTH,
                                                  .bottom = AUTOMATIC_LENGTH}})
          .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(150.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(150.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(150.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(150.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture margin_auto_left_and_right from YGMarginTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 200.0F},
                                    .height = Length{.value = 200.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.width = Length{.value = 50.0F},
                          .height = Length{.value = 50.0F},
                          .margin = Edges<Length>{.left = AUTOMATIC_LENGTH,
                                                  .right = AUTOMATIC_LENGTH}})
          .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.width = Length{.value = 50.0F},
                                          .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(150.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture margin_should_not_be_part_of_max_width from "
          "YGMarginTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 250.0F},
                                    .height = Length{.value = 250.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.width = Length{.value = 100.0F},
                          .height = Length{.value = 100.0F},
                          .maxWidth = Length{.value = 100.0F},
                          .margin =
                              Edges<Length>{.left = Length{.value = 20.0F}}})
          .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(250.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(250.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(250.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(250.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(150.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture max_width from YGMinMaxDimensionTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.height = Length{.value = 10.0F},
                                          .maxWidth = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture min_height_overrides_height from YGMinMaxDimensionTest "
          "matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .height = Length{.value = 50.0F},
                                    .minHeight = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture flex_grow_to_min from YGMinMaxDimensionTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 100.0F},
                                    .minHeight = Length{.value = 100.0F},
                                    .maxHeight = Length{.value = 500.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.flexGrow = 1.0F, .flexShrink = 1.0F})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture min_max_percent_no_width_height from "
          "YGMinMaxDimensionTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .alignItems = Align::flexStart,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0,
                        Style{.minWidth = Length{.unit = LengthUnit::percent,
                                                 .value = 10.0F},
                              .minHeight = Length{.unit = LengthUnit::percent,
                                                  .value = 10.0F},
                              .maxWidth = Length{.unit = LengthUnit::percent,
                                                 .value = 10.0F},
                              .maxHeight = Length{.unit = LengthUnit::percent,
                                                  .value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture padding_container_match_child from YGPaddingTest "
          "matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(
      tree.setStyle(root,
                    Style{.positionType = PositionType::absolute,
                          .padding =
                              Edges<Length>{.left = Length{.value = 10.0F},
                                            .top = Length{.value = 10.0F},
                                            .right = Length{.value = 10.0F},
                                            .bottom = Length{.value = 10.0F}}})
          .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.width = Length{.value = 10.0F},
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture child_with_padding_align_end from YGPaddingTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .justifyContent = Justify::flexEnd,
                                    .alignItems = Align::flexEnd,
                                    .width = Length{.value = 200.0F},
                                    .height = Length{.value = 200.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.width = Length{.value = 100.0F},
                          .height = Length{.value = 100.0F},
                          .padding =
                              Edges<Length>{.left = Length{.value = 20.0F},
                                            .top = Length{.value = 20.0F},
                                            .right = Length{.value = 20.0F},
                                            .bottom = Length{.value = 20.0F}}})
          .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture percentage_width_height from YGPercentageTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .width = Length{.value = 200.0F},
                                    .height = Length{.value = 200.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0,
                        Style{.width = Length{.unit = LengthUnit::percent,
                                              .value = 30.0F},
                              .height = Length{.unit = LengthUnit::percent,
                                               .value = 30.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(140.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture percentage_flex_basis from YGPercentageTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .width = Length{.value = 200.0F},
                                    .height = Length{.value = 200.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0,
                        Style{.flexGrow = 1.0F,
                              .flexBasis = Length{.unit = LengthUnit::percent,
                                                  .value = 50.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1,
                        Style{.flexGrow = 1.0F,
                              .flexBasis = Length{.unit = LengthUnit::percent,
                                                  .value = 25.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(125.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(125.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(125.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(200.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture percentage_position_bottom_right from YGPercentageTest "
          "matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .width = Length{.value = 500.0F},
                                    .height = Length{.value = 500.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.inset =
                              Edges<Length>{
                                  .left = AUTOMATIC_LENGTH,
                                  .top = AUTOMATIC_LENGTH,
                                  .right = Length{.unit = LengthUnit::percent,
                                                  .value = 20.0F},
                                  .bottom = Length{.unit = LengthUnit::percent,
                                                   .value = 10.0F}},
                          .width = Length{.unit = LengthUnit::percent,
                                          .value = 55.0F},
                          .height = Length{.unit = LengthUnit::percent,
                                           .value = 15.0F}})
          .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(-100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(-50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(275.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(500.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(125.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(-50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(275.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(75.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture rounding_flex_basis_flex_grow_row_prime_number_width "
          "from YGRoundingTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  const auto rootChild3 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild3, .index = 3})
          .has_value());
  const auto rootChild4 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild4, .index = 4})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .width = Length{.value = 113.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.flexGrow = 1.0F}).has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.flexGrow = 1.0F}).has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.flexGrow = 1.0F}).has_value());
  REQUIRE(tree.setStyle(rootChild3, Style{.flexGrow = 1.0F}).has_value());
  REQUIRE(tree.setStyle(rootChild4, Style{.flexGrow = 1.0F}).has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(113.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(23.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(23.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(22.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(23.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(68.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(22.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.width ==
        Catch::Approx(23.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(113.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(90.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(23.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(68.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(22.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(45.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(23.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.x ==
        Catch::Approx(23.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.width ==
        Catch::Approx(22.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild3).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.width ==
        Catch::Approx(23.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild4).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "yoga fixture rounding_fractial_input_1 from YGRoundingTest matches Yoga",
    "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild1 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild1, .index = 1})
          .has_value());
  const auto rootChild2 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild2, .index = 2})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 113.4F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild0, Style{.flexGrow = 1.0F,
                                          .flexBasis = Length{.value = 50.0F},
                                          .height = Length{.value = 20.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild1, Style{.flexGrow = 1.0F,
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(rootChild2, Style{.flexGrow = 1.0F,
                                          .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(113.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(64.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(64.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(89.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(24.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(113.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(64.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.y ==
        Catch::Approx(64.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild1).frame.height ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.y ==
        Catch::Approx(89.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild2).frame.height ==
        Catch::Approx(24.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture absolute_layout_width_height_start_top_end_bottom from "
          "YGAbsolutePositionTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.positionType = PositionType::absolute,
                          .inset =
                              Edges<Length>{.left = AUTOMATIC_LENGTH,
                                            .top = Length{.value = 10.0F},
                                            .right = AUTOMATIC_LENGTH,
                                            .bottom = Length{.value = 10.0F},
                                            .start = Length{.value = 10.0F},
                                            .end = Length{.value = 10.0F}},
                          .width = Length{.value = 10.0F},
                          .height = Length{.value = 10.0F}})
          .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(80.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture absolute_layout_align_items_and_justify_content_center "
          "from YGAbsolutePositionTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .justifyContent = Justify::center,
                                    .alignItems = Align::center,
                                    .flexGrow = 1.0F,
                                    .width = Length{.value = 110.0F},
                                    .height = Length{.value = 100.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0, Style{.positionType = PositionType::absolute,
                                      .width = Length{.value = 60.0F},
                                      .height = Length{.value = 40.0F}})
          .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(110.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(110.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(25.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(30.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(60.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(40.0).margin(1e-4).epsilon(0));
}

TEST_CASE("yoga fixture "
          "do_not_clamp_height_of_absolute_node_to_height_of_its_overflow_"
          "hidden_parent from YGAbsolutePositionTest matches Yoga",
          "[layout][yoga-fixture]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto rootChild0 = tree.createNode();
  REQUIRE(
      tree.insertChild(
              ChildPlacement{.parent = root, .child = rootChild0, .index = 0})
          .has_value());
  const auto rootChild0Child0 = tree.createNode();
  REQUIRE(tree.insertChild(ChildPlacement{.parent = rootChild0,
                                          .child = rootChild0Child0,
                                          .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .flexDirection = FlexDirection::row,
                                    .width = Length{.value = 50.0F},
                                    .height = Length{.value = 50.0F},
                                    .overflow = Overflow::hidden})
              .has_value());
  REQUIRE(
      tree.setStyle(rootChild0,
                    Style{.positionType = PositionType::absolute,
                          .inset =
                              Edges<Length>{.left = AUTOMATIC_LENGTH,
                                            .top = Length{.value = 0.0F},
                                            .right = AUTOMATIC_LENGTH,
                                            .bottom = AUTOMATIC_LENGTH,
                                            .start = Length{.value = 0.0F}}})
          .has_value());
  REQUIRE(
      tree.setStyle(rootChild0Child0, Style{.width = Length{.value = 100.0F},
                                            .height = Length{.value = 100.0F}})
          .has_value());
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::ltr})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0Child0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0Child0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0Child0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0Child0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  REQUIRE(
      tree.compute(ComputeOptions{.root = root, .direction = Direction::rtl})
          .has_value());
  CHECK(layoutOf(tree, root).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.width ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.x ==
        Catch::Approx(-50.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0Child0).frame.x ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0Child0).frame.y ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0Child0).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, rootChild0Child0).frame.height ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
}
