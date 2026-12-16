#include "allocation-counter.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <vector>

namespace
{
constexpr auto NODE_COUNT = std::size_t{2000};
constexpr auto ROUNDS = std::size_t{300};
constexpr auto ROOT_BRANCHING = std::size_t{3};
constexpr auto BRANCHING_SPAN = std::size_t{3};
constexpr auto LEAF_LEVEL = std::size_t{5};

nacar::Length points(float value)
{
  return nacar::Length{.unit = nacar::LengthUnit::points, .value = value};
}

nacar::Style sizedStyle(float width, float height)
{
  auto style = nacar::Style{};
  style.width = points(width);
  style.height = points(height);
  return style;
}

nacar::Style containerStyle(std::size_t level)
{
  auto style = nacar::Style{};
  style.flexDirection = level % 2U == 0U ? nacar::FlexDirection::row
                                         : nacar::FlexDirection::column;
  style.wrap = level % 3U == 1U ? nacar::Wrap::wrap : nacar::Wrap::noWrap;
  style.padding = nacar::Edges<nacar::Length>{.left = points(1.0F),
                                              .top = points(1.0F),
                                              .right = points(1.0F),
                                              .bottom = points(1.0F)};
  style.gap = nacar::Gap{.row = points(2.0F), .column = points(2.0F)};
  return style;
}

float leafHeight(std::size_t leafIndex)
{
  return 3.0F + static_cast<float>(leafIndex % 5U);
}

nacar::ComputeOptions viewportOptions(nacar::NodeId root)
{
  return nacar::ComputeOptions{.root = root,
                               .availableWidth = 800.0F,
                               .availableHeight = 600.0F};
}

std::vector<nacar::NodeId> buildTree(nacar::LayoutTree& tree,
                                     nacar::NodeId root)
{
  auto nodes = std::vector<nacar::NodeId>{};
  auto childCounts = std::vector<std::size_t>{0};
  nodes.reserve(NODE_COUNT);
  childCounts.reserve(NODE_COUNT + 1U);
  for (auto index = std::size_t{0}; index < NODE_COUNT; ++index) {
    const auto node = tree.createNode();
    REQUIRE(tree.setStyle(node, sizedStyle(12.0F, 6.0F)).has_value());
    const auto parentSlot = nodes.empty() || index % 5 == 0
                                ? std::size_t{0}
                                : (index * 7) % nodes.size() + 1U;
    const auto parent = parentSlot == 0U ? root : nodes[parentSlot - 1U];
    REQUIRE(tree.insertChild(
                    nacar::ChildPlacement{.parent = parent,
                                          .child = node,
                                          .index = childCounts[parentSlot]})
                .has_value());
    childCounts[parentSlot] += 1U;
    nodes.push_back(node);
    childCounts.push_back(0U);
  }
  return nodes;
}

float initialLeafWidth(std::size_t leafIndex)
{
  return 4.0F + static_cast<float>(leafIndex % 7U);
}

struct Pending
{
  nacar::NodeId parent;
  std::size_t level;
};

struct NestedTree
{
  nacar::LayoutTree tree;
  nacar::NodeId root{};
  std::vector<nacar::NodeId> nodes;
  std::vector<nacar::NodeId> leaves;
  std::vector<float> leafWidths;

  void grow(nacar::NodeId rootNode)
  {
    auto pending =
        std::vector<Pending>{Pending{.parent = rootNode, .level = 0U}};
    while (!pending.empty()) {
      const auto current = pending.back();
      pending.pop_back();
      const auto childLevel = current.level + 1U;
      const auto childCount = ROOT_BRANCHING + current.level % BRANCHING_SPAN;
      for (auto index = std::size_t{0}; index < childCount; ++index) {
        const auto node = tree.createNode();
        if (childLevel == LEAF_LEVEL) {
          const auto leafIndex = leaves.size();
          REQUIRE(tree.setStyle(node, sizedStyle(initialLeafWidth(leafIndex),
                                                 leafHeight(leafIndex)))
                      .has_value());
          leaves.push_back(node);
          leafWidths.push_back(initialLeafWidth(leafIndex));
        }
        else {
          REQUIRE(tree.setStyle(node, containerStyle(childLevel)).has_value());
        }
        REQUIRE(tree.insertChild(nacar::ChildPlacement{.parent = current.parent,
                                                       .child = node,
                                                       .index = index})
                    .has_value());
        nodes.push_back(node);
        if (childLevel != LEAF_LEVEL) {
          pending.push_back(Pending{.parent = node, .level = childLevel});
        }
      }
    }
  }
};

void buildNested(NestedTree& nested)
{
  nested.root = nested.tree.createNode();
  nested.grow(nested.root);
}
}

TEST_CASE("the layout allocation counter sees a heap allocation in this binary",
          "[layout][alloc]")
{
  const auto before = nacar::test::allocationCount();

  const auto block = std::make_unique<std::uint64_t>(1U);
  const std::uint64_t* volatile sink = block.get();

  CHECK(nacar::test::allocationCount() - before >= 1U);
  CHECK(sink == block.get());
}

TEST_CASE("layout passes over a single leaf allocate nothing",
          "[layout][alloc]")
{
  auto tree = nacar::LayoutTree{};
  const auto root = tree.createNode();
  const auto options = viewportOptions(root);
  REQUIRE(tree.compute(options).has_value());

  const auto before = nacar::test::allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    REQUIRE(
        tree.setStyle(root, sizedStyle(static_cast<float>(4 + round % 9), 6.0F))
            .has_value());
    REQUIRE(tree.compute(options).has_value());
  }
  CHECK(nacar::test::allocationCount() - before == 0U);
}

TEST_CASE("layout passes on a 2000-node tree allocate nothing, over 300 passes",
          "[layout][alloc]")
{
  auto tree = nacar::LayoutTree{};
  const auto root = tree.createNode();
  const auto nodes = buildTree(tree, root);
  const auto options = viewportOptions(root);
  REQUIRE(tree.compute(options).has_value());

  const auto before = nacar::test::allocationCount();
  auto last = root;
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    last = nodes[(round * 13) % nodes.size()];
    REQUIRE(
        tree.setStyle(last, sizedStyle(static_cast<float>(4 + round % 9), 6.0F))
            .has_value());
    REQUIRE(tree.compute(options).has_value());
  }
  const auto allocated = nacar::test::allocationCount() - before;
  WARN("allocations during layout passes: " << allocated << " over " << ROUNDS
                                            << " passes");
  CHECK(allocated == 0U);

  const auto layout = tree.nodeLayout(last);
  REQUIRE(layout.has_value());
  CHECK(layout->frame.width == static_cast<float>(4 + (ROUNDS - 1U) % 9));
}

TEST_CASE("layout passes on a nested tree of six levels allocate nothing, and "
          "match a fresh layout",
          "[layout][alloc]")
{
  auto nested = NestedTree{};
  buildNested(nested);
  REQUIRE(nested.leaves.size() > 0U);
  const auto options = viewportOptions(nested.root);
  const auto firstBefore = nacar::test::allocationCount();
  REQUIRE(nested.tree.compute(options).has_value());
  const auto firstPass = nacar::test::allocationCount() - firstBefore;
  WARN("allocations in the first layout pass: " << firstPass);
  CHECK(firstPass == 0U);

  const auto before = nacar::test::allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    const auto leafIndex = (round * 37) % nested.leaves.size();
    const auto width = static_cast<float>(4 + round % 9);
    nested.leafWidths[leafIndex] = width;
    REQUIRE(nested.tree
                .setStyle(nested.leaves[leafIndex],
                          sizedStyle(width, leafHeight(leafIndex)))
                .has_value());
    REQUIRE(nested.tree.compute(options).has_value());
  }
  const auto allocated = nacar::test::allocationCount() - before;
  WARN("allocations during nested layout passes: "
       << allocated << " over " << ROUNDS << " passes, "
       << nested.nodes.size() + 1U << " nodes");
  CHECK(allocated == 0U);

  auto fresh = NestedTree{};
  buildNested(fresh);
  REQUIRE(fresh.nodes.size() == nested.nodes.size());
  for (auto leafIndex = std::size_t{0}; leafIndex < fresh.leaves.size();
       ++leafIndex) {
    REQUIRE(fresh.tree
                .setStyle(fresh.leaves[leafIndex],
                          sizedStyle(nested.leafWidths[leafIndex],
                                     leafHeight(leafIndex)))
                .has_value());
  }
  REQUIRE(fresh.tree.compute(viewportOptions(fresh.root)).has_value());
  auto mismatches = std::size_t{0};
  for (auto index = std::size_t{0}; index < nested.nodes.size(); ++index) {
    const auto actual = nested.tree.nodeLayout(nested.nodes[index]);
    const auto expected = fresh.tree.nodeLayout(fresh.nodes[index]);
    REQUIRE(actual.has_value());
    REQUIRE(expected.has_value());
    if (actual->frame.x != expected->frame.x ||
        actual->frame.y != expected->frame.y ||
        actual->frame.width != expected->frame.width ||
        actual->frame.height != expected->frame.height) {
      mismatches += 1U;
    }
  }
  CHECK(mismatches == 0U);
}
