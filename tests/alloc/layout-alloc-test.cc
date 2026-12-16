#include "allocation-counter.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <vector>

namespace
{
constexpr auto NODE_COUNT = std::size_t{2000};
constexpr auto ROUNDS = std::size_t{300};
constexpr auto YOGA_FLEX_LINE_ALLOCATIONS = std::size_t{481};

nacar::Style sizedStyle(float width, float height)
{
  auto style = nacar::Style{};
  style.width =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = width};
  style.height =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = height};
  return style;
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

TEST_CASE("layout passes on a 2000-node tree allocate only the flex-line "
          "buffers Yoga reserves, 481 over 300 passes",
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
  CHECK(allocated == YOGA_FLEX_LINE_ALLOCATIONS);

  const auto layout = tree.nodeLayout(last);
  REQUIRE(layout.has_value());
  CHECK(layout->frame.width == static_cast<float>(4 + (ROUNDS - 1U) % 9));
}
