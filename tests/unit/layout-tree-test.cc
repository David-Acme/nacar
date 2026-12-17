#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <cstddef>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/layout/layout-errors.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/measure.hxx>
#include <nacar/layout/style.hxx>
#include <utility>
#include <vector>
#include <yoga/YGNode.h>
#include <yoga/event/event.h>

using nacar::ChildPlacement;
using nacar::ComputeOptions;
using nacar::Display;
using nacar::Edges;
using nacar::FlexDirection;
using nacar::LayoutTree;
using nacar::Length;
using nacar::MeasureFunction;
using nacar::MeasureRequest;
using nacar::NodeId;
using nacar::NodeLayout;
using nacar::PositionType;
using nacar::Size;
using nacar::Style;

namespace
{
constexpr std::size_t LEAF_COUNT = 10000;
constexpr std::size_t GROWTH_COUNT = 1000;

NodeLayout layoutOf(const LayoutTree& tree, NodeId node)
{
  const auto layout = tree.nodeLayout(node);
  REQUIRE(layout.has_value());
  return layout.value();
}

bool onGrid(float value, float scale)
{
  const auto scaled = static_cast<double>(value) * static_cast<double>(scale);
  return std::fabs(scaled - std::round(scaled)) < 1e-3;
}

Size fixedSize(float width, float height)
{
  return Size{.width = width, .height = height};
}

struct FlakyMeasure
{
  int calls = 0;
};

Size flakyMeasure(void* context, const MeasureRequest&)
{
  auto* flaky = static_cast<FlakyMeasure*>(context);
  flaky->calls += 1;
  if (flaky->calls == 1) {
    return fixedSize(std::numeric_limits<float>::quiet_NaN(), 1.0F);
  }
  return fixedSize(10.0F, 20.0F);
}

struct SizedLeaf
{
  Size size;
};

Size sizedLeaf(void* context, const MeasureRequest&)
{
  return static_cast<SizedLeaf*>(context)->size;
}

struct RowNodes
{
  NodeId root;
  NodeId first;
  NodeId second;
};

struct BuildRowSpec
{
  LayoutTree& tree;
  SizedLeaf& first;
  SizedLeaf& second;
};

RowNodes buildRow(BuildRowSpec spec)
{
  const auto root = spec.tree.createNode();
  const auto firstNode = spec.tree.createNode();
  const auto secondNode = spec.tree.createNode();
  REQUIRE(spec.tree.setStyle(root, Style{.flexDirection = FlexDirection::row})
              .has_value());
  REQUIRE(
      spec.tree
          .insertChild(
              ChildPlacement{.parent = root, .child = firstNode, .index = 0})
          .has_value());
  REQUIRE(
      spec.tree
          .insertChild(
              ChildPlacement{.parent = root, .child = secondNode, .index = 1})
          .has_value());
  REQUIRE(spec.tree
              .setMeasure(firstNode, MeasureFunction{.callback = sizedLeaf,
                                                     .context = &spec.first})
              .has_value());
  REQUIRE(spec.tree
              .setMeasure(secondNode, MeasureFunction{.callback = sizedLeaf,
                                                      .context = &spec.second})
              .has_value());
  return RowNodes{.root = root, .first = firstNode, .second = secondNode};
}

struct GrowRowNodes
{
  NodeId root;
  NodeId leaf;
  NodeId grow;
};

GrowRowNodes buildGrowRow(LayoutTree& tree, SizedLeaf& leaf)
{
  const auto root = tree.createNode();
  const auto leafNode = tree.createNode();
  const auto growNode = tree.createNode();
  REQUIRE(tree.setStyle(root, Style{.flexDirection = FlexDirection::row})
              .has_value());
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leafNode, .index = 0})
              .has_value());
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = growNode, .index = 1})
              .has_value());
  REQUIRE(tree.setStyle(growNode, Style{.flexGrow = 1.0F}).has_value());
  REQUIRE(tree.setMeasure(leafNode, MeasureFunction{.callback = sizedLeaf,
                                                    .context = &leaf})
              .has_value());
  return GrowRowNodes{.root = root, .leaf = leafNode, .grow = growNode};
}

struct YogaNodeCount
{
  YogaNodeCount()
  {
    facebook::yoga::Event::reset();
    facebook::yoga::Event::subscribe([this](YGNodeConstRef,
                                            facebook::yoga::Event::Type type,
                                            facebook::yoga::Event::Data) {
      if (type == facebook::yoga::Event::NodeAllocation) {
        live += 1;
      }
      else if (type == facebook::yoga::Event::NodeDeallocation) {
        live -= 1;
      }
    });
  }
  ~YogaNodeCount() { facebook::yoga::Event::reset(); }
  YogaNodeCount(const YogaNodeCount&) = delete;
  YogaNodeCount& operator=(const YogaNodeCount&) = delete;
  YogaNodeCount(YogaNodeCount&&) = delete;
  YogaNodeCount& operator=(YogaNodeCount&&) = delete;

  int live = 0;
};
}

TEST_CASE("insertChild rejects an unknown node", "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const NodeId unknown{.slot = 99, .generation = 1};
  const auto result = tree.insertChild(
      ChildPlacement{.parent = unknown, .child = root, .index = 0});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::INVALID_NODE));
}

TEST_CASE("insertChild rejects a child that already has a parent",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto other = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  const auto result = tree.insertChild(
      ChildPlacement{.parent = other, .child = child, .index = 0});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::ALREADY_ATTACHED));
}

TEST_CASE("insertChild rejects an index past the last child",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  const auto result = tree.insertChild(
      ChildPlacement{.parent = root, .child = child, .index = 1});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::INDEX_OUT_OF_RANGE));
}

TEST_CASE("insertChild rejects a cycle", "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto top = tree.createNode();
  const auto bottom = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = top, .child = bottom, .index = 0})
              .has_value());
  const auto result = tree.insertChild(
      ChildPlacement{.parent = bottom, .child = top, .index = 0});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::CYCLE));
}

TEST_CASE("a measured leaf rejects children and setMeasure rejects a parent",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto leaf = tree.createNode();
  const auto child = tree.createNode();
  const auto parent = tree.createNode();
  REQUIRE(tree.setMeasure(leaf,
                          MeasureFunction{.callback =
                                              [](void*, const MeasureRequest&) {
                                                return fixedSize(1.0F, 1.0F);
                                              }})
              .has_value());
  const auto insert = tree.insertChild(
      ChildPlacement{.parent = leaf, .child = child, .index = 0});
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = parent, .child = child, .index = 0})
              .has_value());
  const auto measure =
      tree.setMeasure(parent, MeasureFunction{
                                  .callback = [](void*, const MeasureRequest&) {
                                    return fixedSize(1.0F, 1.0F);
                                  }});

  REQUIRE_FALSE(insert.has_value());
  CHECK(nacar::is(insert.error(), nacar::layout_errors::MEASURED_HAS_CHILDREN));
  REQUIRE_FALSE(measure.has_value());
  CHECK(
      nacar::is(measure.error(), nacar::layout_errors::MEASURED_HAS_CHILDREN));
}

TEST_CASE("setMeasure rejects an empty function", "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto leaf = tree.createNode();
  const auto result = tree.setMeasure(leaf, nacar::MeasureFunction{});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::INVALID_MEASURE));
}

TEST_CASE("removeChild rejects a node that is not its child",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto loose = tree.createNode();
  const auto result = tree.removeChild(root, loose);

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::NOT_CHILD));
}

TEST_CASE("markDirty rejects a node without a measure function",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto node = tree.createNode();
  const auto result = tree.markDirty(node);

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::NOT_MEASURED));
}

TEST_CASE("compute rejects a node that has a parent", "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  const auto result = tree.compute(ComputeOptions{.root = child});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::NOT_ROOT));
}

TEST_CASE("a measure that reports a negative size is rejected",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leaf, .index = 0})
              .has_value());
  REQUIRE(tree.setMeasure(leaf,
                          MeasureFunction{.callback =
                                              [](void*, const MeasureRequest&) {
                                                return fixedSize(-1.0F, 1.0F);
                                              }})
              .has_value());
  const auto result = tree.compute(ComputeOptions{.root = root});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::INVALID_MEASURE));
}

TEST_CASE("a leaf whose measure failed lays out after setMeasure replaces it",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leaf, .index = 0})
              .has_value());
  REQUIRE(tree.setMeasure(leaf,
                          MeasureFunction{.callback =
                                              [](void*, const MeasureRequest&) {
                                                return fixedSize(-1.0F, 1.0F);
                                              }})
              .has_value());
  REQUIRE_FALSE(tree.compute(ComputeOptions{.root = root}).has_value());
  REQUIRE(tree.setMeasure(leaf,
                          MeasureFunction{.callback =
                                              [](void*, const MeasureRequest&) {
                                                return fixedSize(10.0F, 20.0F);
                                              }})
              .has_value());

  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());
  CHECK(layoutOf(tree, leaf).frame.width == 10.0F);
  CHECK(layoutOf(tree, leaf).frame.height == 20.0F);
}

TEST_CASE("a measure that failed is called again on the next compute",
          "[layout][tree][errors]")
{
  auto flaky = FlakyMeasure{};
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leaf, .index = 0})
              .has_value());
  REQUIRE(tree.setMeasure(leaf, MeasureFunction{.callback = flakyMeasure,
                                                .context = &flaky})
              .has_value());

  const auto first = tree.compute(ComputeOptions{.root = root});
  REQUIRE_FALSE(first.has_value());
  CHECK(nacar::is(first.error(), nacar::layout_errors::INVALID_MEASURE));
  const auto callsAfterFirst = flaky.calls;

  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());
  CHECK(flaky.calls > callsAfterFirst);
  CHECK(layoutOf(tree, leaf).frame.width == 10.0F);
  CHECK(layoutOf(tree, leaf).frame.height == 20.0F);
}

TEST_CASE(
    "compute after a failed measure matches a fresh tree once the measure "
    "is fixed",
    "[layout][tree][errors]")
{
  auto first = SizedLeaf{.size = fixedSize(-1.0F, 1.0F)};
  auto second = SizedLeaf{.size = fixedSize(30.0F, 12.0F)};
  LayoutTree recovered;
  const auto built = buildRow(
      BuildRowSpec{.tree = recovered, .first = first, .second = second});
  const auto options = ComputeOptions{.root = built.root,
                                      .availableWidth = 100.0F,
                                      .availableHeight = 50.0F};

  const auto failed = recovered.compute(options);
  REQUIRE_FALSE(failed.has_value());
  CHECK(nacar::is(failed.error(), nacar::layout_errors::INVALID_MEASURE));

  first.size = fixedSize(20.0F, 8.0F);
  REQUIRE(recovered.compute(options).has_value());

  auto freshFirst = SizedLeaf{.size = fixedSize(20.0F, 8.0F)};
  auto freshSecond = SizedLeaf{.size = fixedSize(30.0F, 12.0F)};
  LayoutTree fresh;
  const auto expected = buildRow(
      BuildRowSpec{.tree = fresh, .first = freshFirst, .second = freshSecond});
  REQUIRE(fresh
              .compute(ComputeOptions{.root = expected.root,
                                      .availableWidth = 100.0F,
                                      .availableHeight = 50.0F})
              .has_value());

  CHECK(layoutOf(recovered, built.first).frame.width == 20.0F);
  CHECK(layoutOf(recovered, built.second).frame.x == 20.0F);
  const auto pairs = std::array<std::pair<NodeId, NodeId>, 3>{
      {{built.root, expected.root},
       {built.first, expected.first},
       {built.second, expected.second}}};
  for (const auto& [actualNode, wantedNode] : pairs) {
    const auto actual = layoutOf(recovered, actualNode).frame;
    const auto wanted = layoutOf(fresh, wantedNode).frame;
    CHECK(actual.x == wanted.x);
    CHECK(actual.y == wanted.y);
    CHECK(actual.width == wanted.width);
    CHECK(actual.height == wanted.height);
  }
}

TEST_CASE("a flex-grow sibling matches a fresh tree after a failed measure is "
          "fixed, for every kind of invalid size",
          "[layout][tree][errors]")
{
  const auto invalidSizes = std::array<Size, 5>{{
      fixedSize(-1.0F, 1.0F),
      fixedSize(1.0F, -1.0F),
      fixedSize(std::numeric_limits<float>::quiet_NaN(), 1.0F),
      fixedSize(1.0F, std::numeric_limits<float>::quiet_NaN()),
      fixedSize(std::numeric_limits<float>::infinity(), 1.0F),
  }};
  for (const auto invalid : invalidSizes) {
    auto leaf = SizedLeaf{.size = invalid};
    LayoutTree recovered;
    const auto built = buildGrowRow(recovered, leaf);
    const auto options = ComputeOptions{.root = built.root,
                                        .availableWidth = 100.0F,
                                        .availableHeight = 50.0F};

    const auto failed = recovered.compute(options);
    REQUIRE_FALSE(failed.has_value());
    CHECK(nacar::is(failed.error(), nacar::layout_errors::INVALID_MEASURE));
    REQUIRE_FALSE(recovered.compute(options).has_value());

    leaf.size = fixedSize(20.0F, 8.0F);
    REQUIRE(recovered.compute(options).has_value());

    auto freshLeaf = SizedLeaf{.size = fixedSize(20.0F, 8.0F)};
    LayoutTree fresh;
    const auto expected = buildGrowRow(fresh, freshLeaf);
    REQUIRE(fresh
                .compute(ComputeOptions{.root = expected.root,
                                        .availableWidth = 100.0F,
                                        .availableHeight = 50.0F})
                .has_value());

    const auto pairs =
        std::array<std::pair<NodeId, NodeId>, 3>{{{built.root, expected.root},
                                                  {built.leaf, expected.leaf},
                                                  {built.grow, expected.grow}}};
    for (const auto& [actualNode, wantedNode] : pairs) {
      const auto actual = layoutOf(recovered, actualNode).frame;
      const auto wanted = layoutOf(fresh, wantedNode).frame;
      CHECK(actual.x == wanted.x);
      CHECK(actual.y == wanted.y);
      CHECK(actual.width == wanted.width);
      CHECK(actual.height == wanted.height);
    }
  }
}

TEST_CASE("destroying a tree frees every Yoga node it created",
          "[layout][tree]")
{
  const auto nodes = YogaNodeCount{};
  auto first = SizedLeaf{.size = fixedSize(10.0F, 5.0F)};
  auto second = SizedLeaf{.size = fixedSize(20.0F, 5.0F)};
  {
    LayoutTree tree;
    const auto built =
        buildRow(BuildRowSpec{.tree = tree, .first = first, .second = second});
    REQUIRE(tree.compute(ComputeOptions{.root = built.root,
                                        .availableWidth = 100.0F,
                                        .availableHeight = 50.0F})
                .has_value());
    CHECK(nodes.live == 3);
  }
  CHECK(nodes.live == 0);
}

TEST_CASE("each measured leaf keeps its own context after the storage grows",
          "[layout][tree][measure]")
{
  auto firstCalls = 0;
  auto secondCalls = 0;
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto first = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = first, .index = 0})
              .has_value());
  REQUIRE(tree.setMeasure(first,
                          MeasureFunction{.callback =
                                              [](void* context,
                                                 const MeasureRequest&) {
                                                ++*static_cast<int*>(context);
                                                return fixedSize(10.0F, 10.0F);
                                              },
                                          .context = &firstCalls})
              .has_value());
  for (auto index = std::size_t{0}; index < GROWTH_COUNT; ++index) {
    tree.createNode();
  }
  const auto second = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = second, .index = 1})
              .has_value());
  REQUIRE(tree.setMeasure(second,
                          MeasureFunction{.callback =
                                              [](void* context,
                                                 const MeasureRequest&) {
                                                ++*static_cast<int*>(context);
                                                return fixedSize(20.0F, 30.0F);
                                              },
                                          .context = &secondCalls})
              .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());

  CHECK(firstCalls > 0);
  CHECK(secondCalls > 0);
  CHECK(layoutOf(tree, first).frame.height == 10.0F);
  CHECK(layoutOf(tree, second).frame.height == 30.0F);
}

TEST_CASE("a removed node id keeps failing after its slot is reused and the "
          "storage grows",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(tree.removeChild(root, child).has_value());
  const auto reused = tree.createNode();
  for (auto index = std::size_t{0}; index < GROWTH_COUNT; ++index) {
    tree.createNode();
  }

  CHECK(reused.slot == child.slot);
  CHECK(tree.style(reused).has_value());
  const auto read = tree.style(child);
  REQUIRE_FALSE(read.has_value());
  CHECK(nacar::is(read.error(), nacar::layout_errors::INVALID_NODE));
  const auto styled = tree.setStyle(child, Style{});
  REQUIRE_FALSE(styled.has_value());
  CHECK(nacar::is(styled.error(), nacar::layout_errors::INVALID_NODE));
}

TEST_CASE("unknown node ids are rejected by every operation",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const NodeId unknown{.slot = 99, .generation = 1};

  const auto style = tree.setStyle(unknown, Style{});
  REQUIRE_FALSE(style.has_value());
  CHECK(nacar::is(style.error(), nacar::layout_errors::INVALID_NODE));

  const auto read = tree.style(unknown);
  REQUIRE_FALSE(read.has_value());
  CHECK(nacar::is(read.error(), nacar::layout_errors::INVALID_NODE));

  const auto measure =
      tree.setMeasure(unknown,
                      MeasureFunction{
                          .callback = [](void*, const MeasureRequest&) {
                            return fixedSize(1.0F, 1.0F);
                          }});
  REQUIRE_FALSE(measure.has_value());
  CHECK(nacar::is(measure.error(), nacar::layout_errors::INVALID_NODE));

  const auto dirty = tree.isDirty(unknown);
  REQUIRE_FALSE(dirty.has_value());
  CHECK(nacar::is(dirty.error(), nacar::layout_errors::INVALID_NODE));

  const auto layout = tree.nodeLayout(unknown);
  REQUIRE_FALSE(layout.has_value());
  CHECK(nacar::is(layout.error(), nacar::layout_errors::INVALID_NODE));

  const auto removed = tree.removeChild(unknown, root);
  REQUIRE_FALSE(removed.has_value());
  CHECK(nacar::is(removed.error(), nacar::layout_errors::INVALID_NODE));

  const auto computed = tree.compute(ComputeOptions{.root = unknown});
  REQUIRE_FALSE(computed.has_value());
  CHECK(nacar::is(computed.error(), nacar::layout_errors::INVALID_NODE));
}

TEST_CASE(
    "removed subtrees invalidate their ids and generations are not reused",
    "[layout][tree][ids]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto middle = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = middle, .index = 0})
              .has_value());
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = middle, .child = leaf, .index = 0})
              .has_value());
  CHECK(tree.liveNodes() == 3);

  REQUIRE(tree.removeChild(root, middle).has_value());

  CHECK(tree.liveNodes() == 1);
  CHECK_FALSE(tree.style(middle).has_value());
  CHECK_FALSE(tree.nodeLayout(leaf).has_value());
  const auto fresh = tree.createNode();
  CHECK_FALSE(fresh == middle);
  CHECK_FALSE(fresh == leaf);
  CHECK(tree.liveNodes() == 2);
  CHECK_FALSE(tree.nodeLayout(middle).has_value());
  CHECK(tree.nodeLayout(fresh).has_value());
}

TEST_CASE("dirty state follows measure and style changes",
          "[layout][tree][dirty]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leaf, .index = 0})
              .has_value());
  REQUIRE(tree.setMeasure(leaf,
                          MeasureFunction{.callback =
                                              [](void*, const MeasureRequest&) {
                                                return fixedSize(10.0F, 10.0F);
                                              }})
              .has_value());
  CHECK(tree.isDirty(leaf).value());

  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());
  CHECK_FALSE(tree.isDirty(leaf).value());

  REQUIRE(
      tree.setStyle(leaf, Style{.width = Length{.value = 10.0F}}).has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());
  REQUIRE(
      tree.setStyle(leaf, Style{.width = Length{.value = 10.0F}}).has_value());
  CHECK_FALSE(tree.isDirty(leaf).value());

  REQUIRE(
      tree.setStyle(leaf, Style{.width = Length{.value = 20.0F}}).has_value());
  CHECK(tree.isDirty(leaf).value());
}

TEST_CASE("compute re-measures only leaves whose content changed",
          "[layout][tree][dirty]")
{
  int firstCalls = 0;
  int secondCalls = 0;
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto first = tree.createNode();
  const auto second = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = first, .index = 0})
              .has_value());
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = second, .index = 1})
              .has_value());
  REQUIRE(tree.setMeasure(first,
                          MeasureFunction{.callback =
                                              [](void* context,
                                                 const MeasureRequest&) {
                                                ++*static_cast<int*>(context);
                                                return fixedSize(10.0F, 10.0F);
                                              },
                                          .context = &firstCalls})
              .has_value());
  REQUIRE(tree.setMeasure(second,
                          MeasureFunction{.callback =
                                              [](void* context,
                                                 const MeasureRequest&) {
                                                ++*static_cast<int*>(context);
                                                return fixedSize(10.0F, 10.0F);
                                              },
                                          .context = &secondCalls})
              .has_value());
  const auto options = ComputeOptions{.root = root, .availableWidth = 100.0F};

  REQUIRE(tree.compute(options).has_value());
  const auto firstAfterFirst = firstCalls;
  const auto secondAfterFirst = secondCalls;
  CHECK(firstAfterFirst > 0);
  CHECK(secondAfterFirst > 0);

  REQUIRE(tree.compute(options).has_value());
  CHECK(firstCalls == firstAfterFirst);
  CHECK(secondCalls == secondAfterFirst);

  REQUIRE(tree.markDirty(first).has_value());
  REQUIRE(tree.compute(options).has_value());
  CHECK(firstCalls > firstAfterFirst);
  CHECK(secondCalls == secondAfterFirst);
}

TEST_CASE("changed flags mark only nodes laid out again",
          "[layout][tree][dirty]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leaf, .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(leaf, Style{.width = Length{.value = 10.0F},
                                    .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());
  CHECK(layoutOf(tree, leaf).changed);

  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());
  CHECK_FALSE(layoutOf(tree, leaf).changed);

  REQUIRE(tree.setStyle(leaf, Style{.width = Length{.value = 20.0F},
                                    .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());
  CHECK(layoutOf(tree, leaf).changed);
}

TEST_CASE("display none collapses a child and leaves its siblings in place",
          "[layout][tree]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto first = tree.createNode();
  const auto hidden = tree.createNode();
  const auto last = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = first, .index = 0})
              .has_value());
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = hidden, .index = 1})
              .has_value());
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = last, .index = 2})
              .has_value());
  REQUIRE(tree.setStyle(root, Style{.flexDirection = nacar::FlexDirection::row,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(first, Style{.width = Length{.value = 10.0F},
                                     .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(hidden, Style{.display = Display::none,
                                      .width = Length{.value = 50.0F},
                                      .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.setStyle(last, Style{.width = Length{.value = 10.0F},
                                    .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());

  CHECK(layoutOf(tree, hidden).frame.width ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, hidden).frame.height ==
        Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, last).frame.x ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("aspect ratio derives the missing height", "[layout][tree]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 200.0F},
                                    .height = Length{.value = 200.0F}})
              .has_value());
  REQUIRE(tree.setStyle(child, Style{.width = Length{.value = 100.0F},
                                     .aspectRatio = 2.0F})
              .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());

  CHECK(layoutOf(tree, child).frame.width ==
        Catch::Approx(100.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).frame.height ==
        Catch::Approx(50.0).margin(1e-4).epsilon(0));
}

TEST_CASE("resolved padding and border are reported on the node layout",
          "[layout][tree]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(child,
                        Style{.padding =
                                  Edges<Length>{.left = Length{.value = 5.0F},
                                                .top = Length{.value = 3.0F}},
                              .border = Edges<float>{.right = 2.0F}})
              .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());

  const auto layout = layoutOf(tree, child);
  CHECK(layout.padding.left == Catch::Approx(5.0).margin(1e-4).epsilon(0));
  CHECK(layout.padding.top == Catch::Approx(3.0).margin(1e-4).epsilon(0));
  CHECK(layout.border.right == Catch::Approx(2.0).margin(1e-4).epsilon(0));
}

TEST_CASE("rounding keeps every frame edge on the pixel grid",
          "[layout][tree][rounding]")
{
  const auto scale = GENERATE(1.0F, 1.5F, 2.0F, 3.0F);
  LayoutTree tree;
  const auto root = tree.createNode();
  REQUIRE(tree.setStyle(root, Style{.flexDirection = nacar::FlexDirection::row,
                                    .width = Length{.value = 31.9F},
                                    .height = Length{.value = 10.0F}})
              .has_value());
  std::vector<NodeId> leaves;
  for (std::size_t index = 0; index < 3; ++index) {
    const auto leaf = tree.createNode();
    REQUIRE(
        tree.insertChild(
                ChildPlacement{.parent = root, .child = leaf, .index = index})
            .has_value());
    REQUIRE(
        tree.setMeasure(leaf,
                        MeasureFunction{.callback =
                                            [](void*, const MeasureRequest&) {
                                              return fixedSize(10.3F, 3.7F);
                                            }})
            .has_value());
    leaves.push_back(leaf);
  }
  REQUIRE(tree.compute(ComputeOptions{.root = root, .pointScale = scale})
              .has_value());

  for (const auto leaf : leaves) {
    const auto frame = layoutOf(tree, leaf).frame;
    CHECK(onGrid(frame.x, scale));
    CHECK(onGrid(frame.y, scale));
    CHECK(onGrid(frame.x + frame.width, scale));
    CHECK(onGrid(frame.y + frame.height, scale));
  }
}

TEST_CASE("changing the point scale rescales the same tree",
          "[layout][tree][rounding]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leaf, .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(leaf, Style{.width = Length{.value = 10.3F},
                                    .height = Length{.value = 10.0F}})
              .has_value());

  REQUIRE(tree.compute(ComputeOptions{.root = root, .pointScale = 1.0F})
              .has_value());
  CHECK(layoutOf(tree, leaf).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));

  REQUIRE(tree.compute(ComputeOptions{.root = root, .pointScale = 2.0F})
              .has_value());
  CHECK(layoutOf(tree, leaf).frame.width ==
        Catch::Approx(10.5).margin(1e-4).epsilon(0));
}

TEST_CASE(
    "a 10000 node column computes once and updates after one leaf changes",
    "[layout][tree][scale]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  std::vector<NodeId> leaves;
  leaves.reserve(LEAF_COUNT);
  for (std::size_t index = 0; index < LEAF_COUNT; ++index) {
    const auto leaf = tree.createNode();
    REQUIRE(
        tree.insertChild(
                ChildPlacement{.parent = root, .child = leaf, .index = index})
            .has_value());
    REQUIRE(tree.setStyle(leaf, Style{.width = Length{.value = 1.0F},
                                      .height = Length{.value = 1.0F}})
                .has_value());
    leaves.push_back(leaf);
  }
  REQUIRE(tree.compute(ComputeOptions{.root = root, .availableWidth = 10.0F})
              .has_value());

  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(10000.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, leaves.back()).frame.y ==
        Catch::Approx(9999.0).margin(1e-4).epsilon(0));

  REQUIRE(tree.setStyle(leaves[5000], Style{.width = Length{.value = 1.0F},
                                            .height = Length{.value = 5.0F}})
              .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root, .availableWidth = 10.0F})
              .has_value());

  CHECK(layoutOf(tree, root).frame.height ==
        Catch::Approx(10004.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, leaves[5000]).frame.height ==
        Catch::Approx(5.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, leaves.back()).frame.y ==
        Catch::Approx(10003.0).margin(1e-4).epsilon(0));
  CHECK(tree.liveNodes() == LEAF_COUNT + 1);
}

TEST_CASE("percent inset and padding resolve against the parent width",
          "[layout][tree]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(root, Style{.positionType = PositionType::absolute,
                                    .width = Length{.value = 200.0F},
                                    .height = Length{.value = 50.0F}})
              .has_value());
  REQUIRE(
      tree.setStyle(child,
                    Style{.inset =
                              Edges<Length>{
                                  .left =
                                      Length{.unit = nacar::LengthUnit::percent,
                                             .value = 10.0F}},
                          .padding =
                              Edges<Length>{
                                  .left =
                                      Length{.unit = nacar::LengthUnit::percent,
                                             .value = 10.0F}}})
          .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());

  CHECK(layoutOf(tree, child).frame.x ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
  CHECK(layoutOf(tree, child).padding.left ==
        Catch::Approx(20.0).margin(1e-4).epsilon(0));
}

TEST_CASE("baseline items, space-evenly content and scroll overflow lay out",
          "[layout][tree]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(tree.setStyle(root, Style{.wrap = nacar::Wrap::wrap,
                                    .alignItems = nacar::Align::baseline,
                                    .alignContent = nacar::Align::spaceEvenly,
                                    .width = Length{.value = 100.0F},
                                    .height = Length{.value = 100.0F},
                                    .overflow = nacar::Overflow::scroll})
              .has_value());
  REQUIRE(tree.setStyle(child, Style{.width = Length{.value = 10.0F},
                                     .height = Length{.value = 10.0F}})
              .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());

  CHECK(layoutOf(tree, child).frame.width ==
        Catch::Approx(10.0).margin(1e-4).epsilon(0));
}

TEST_CASE("a measure that reports a zero width lays out with zero width",
          "[layout][tree]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leaf, .index = 0})
              .has_value());
  REQUIRE(tree.setMeasure(leaf,
                          MeasureFunction{.callback =
                                              [](void*, const MeasureRequest&) {
                                                return fixedSize(0.0F, 4.0F);
                                              }})
              .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());

  const auto layout = layoutOf(tree, leaf);
  CHECK(layout.frame.width == Catch::Approx(0.0).margin(1e-4).epsilon(0));
  CHECK(layout.frame.height == Catch::Approx(4.0).margin(1e-4).epsilon(0));
}

TEST_CASE("a measure that reports an infinite height is rejected",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leaf, .index = 0})
              .has_value());
  REQUIRE(tree.setMeasure(leaf,
                          MeasureFunction{
                              .callback =
                                  [](void*, const MeasureRequest&) {
                                    return fixedSize(
                                        1.0F,
                                        std::numeric_limits<float>::infinity());
                                  }})
              .has_value());
  const auto result = tree.compute(ComputeOptions{.root = root});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::INVALID_MEASURE));
}

TEST_CASE("a measure without a width constraint receives the undefined mode",
          "[layout][tree]")
{
  struct RecordedRequest
  {
    bool called = false;
    nacar::MeasureMode widthMode = nacar::MeasureMode::exactly;
  };
  auto recorded = RecordedRequest{};
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leaf, .index = 0})
              .has_value());
  REQUIRE(
      tree.setMeasure(leaf,
                      MeasureFunction{.callback =
                                          [](void* context,
                                             const MeasureRequest& request) {
                                            auto* seen =
                                                static_cast<RecordedRequest*>(
                                                    context);
                                            seen->called = true;
                                            seen->widthMode =
                                                request.width.mode;
                                            return fixedSize(1.0F, 1.0F);
                                          },
                                      .context = &recorded})
          .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());

  CHECK(recorded.called);
  CHECK(recorded.widthMode == nacar::MeasureMode::undefined);
}

TEST_CASE("a node id one past the last slot is unknown",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  REQUIRE(tree.style(root).has_value());

  const NodeId next{.slot = 1, .generation = 1};
  const auto read = tree.style(next);
  REQUIRE_FALSE(read.has_value());
  CHECK(nacar::is(read.error(), nacar::layout_errors::INVALID_NODE));

  const auto set = tree.setStyle(next, Style{});
  REQUIRE_FALSE(set.has_value());
  CHECK(nacar::is(set.error(), nacar::layout_errors::INVALID_NODE));
}

TEST_CASE("setMeasure marks a leaf dirty again after it was laid out",
          "[layout][tree][dirty]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto leaf = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = leaf, .index = 0})
              .has_value());
  REQUIRE(tree.setMeasure(leaf,
                          MeasureFunction{.callback =
                                              [](void*, const MeasureRequest&) {
                                                return fixedSize(10.0F, 10.0F);
                                              }})
              .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());
  REQUIRE_FALSE(tree.isDirty(leaf).value());

  REQUIRE(tree.setMeasure(leaf,
                          MeasureFunction{.callback =
                                              [](void*, const MeasureRequest&) {
                                                return fixedSize(20.0F, 20.0F);
                                              }})
              .has_value());
  CHECK(tree.isDirty(leaf).value());
}

TEST_CASE("padding and border are read back for each side", "[layout][tree]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  const auto child = tree.createNode();
  REQUIRE(tree.insertChild(
                  ChildPlacement{.parent = root, .child = child, .index = 0})
              .has_value());
  REQUIRE(
      tree.setStyle(child,
                    Style{.padding =
                              Edges<Length>{.left = Length{.value = 1.0F},
                                            .top = Length{.value = 2.0F},
                                            .right = Length{.value = 4.0F},
                                            .bottom = Length{.value = 8.0F}},
                          .border = Edges<float>{.left = 16.0F,
                                                 .top = 32.0F,
                                                 .right = 64.0F,
                                                 .bottom = 128.0F}})
          .has_value());
  REQUIRE(tree.compute(ComputeOptions{.root = root}).has_value());

  const auto layout = layoutOf(tree, child);
  CHECK(layout.padding.left == Catch::Approx(1.0).margin(1e-4).epsilon(0));
  CHECK(layout.padding.top == Catch::Approx(2.0).margin(1e-4).epsilon(0));
  CHECK(layout.padding.right == Catch::Approx(4.0).margin(1e-4).epsilon(0));
  CHECK(layout.padding.bottom == Catch::Approx(8.0).margin(1e-4).epsilon(0));
  CHECK(layout.border.left == Catch::Approx(16.0).margin(1e-4).epsilon(0));
  CHECK(layout.border.top == Catch::Approx(32.0).margin(1e-4).epsilon(0));
  CHECK(layout.border.right == Catch::Approx(64.0).margin(1e-4).epsilon(0));
  CHECK(layout.border.bottom == Catch::Approx(128.0).margin(1e-4).epsilon(0));
}

TEST_CASE("markDirty rejects an id that is not in the tree",
          "[layout][tree][errors]")
{
  LayoutTree tree;
  const auto root = tree.createNode();
  REQUIRE(tree.setMeasure(root,
                          MeasureFunction{.callback =
                                              [](void*, const MeasureRequest&) {
                                                return fixedSize(1.0F, 1.0F);
                                              }})
              .has_value());
  const NodeId unknown{.slot = 99, .generation = 1};

  const auto result = tree.markDirty(unknown);
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::INVALID_NODE));
}
