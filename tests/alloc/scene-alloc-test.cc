#include "allocation-counter.hxx"
#include "scene/damage.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <utility>
#include <vector>

namespace
{
constexpr auto NODE_COUNT = std::size_t{2000};
constexpr auto ROUNDS = std::size_t{300};
constexpr auto POINTS_PER_ROUND = std::size_t{20};
constexpr auto ROOT_BRANCHING = std::size_t{3};
constexpr auto BRANCHING_SPAN = std::size_t{3};
constexpr auto LEAF_LEVEL = std::size_t{5};
constexpr auto VIEWPORT =
    nacar::scene::Viewport{.width = 800.0F, .height = 600.0F};

using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Point;
using nacar::scene::Scene;

nacar::Style sizedStyle(float width, float height)
{
  auto style = nacar::Style{};
  style.width =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = width};
  style.height =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = height};
  return style;
}

std::vector<NodeHandle> buildTree(Scene& scene)
{
  auto handles = std::vector<NodeHandle>{};
  handles.reserve(NODE_COUNT);
  for (auto index = std::size_t{0}; index < NODE_COUNT; ++index) {
    const auto node = scene.createNode(NodeKind::rect);
    REQUIRE(node.has_value());
    REQUIRE(scene.setStyle(*node, sizedStyle(12.0F, 6.0F)).has_value());
    const auto parent = handles.empty() || index % 5 == 0
                            ? scene.root()
                            : handles[(index * 7) % handles.size()];
    REQUIRE(scene.appendChild(parent, *node).has_value());
    handles.push_back(*node);
  }
  for (const auto node : handles) {
    REQUIRE(scene.setFill(node, Color{.red = 1}).has_value());
  }
  return handles;
}

nacar::Length points(float value)
{
  return nacar::Length{.unit = nacar::LengthUnit::points, .value = value};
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

nacar::Style scatteredStyle(std::size_t index, float shift)
{
  auto style = sizedStyle(4.0F, 4.0F);
  style.positionType = nacar::PositionType::absolute;
  const auto column = index % 8U;
  const auto row = index / 8U;
  style.inset.left = points(shift + 20.0F * static_cast<float>(column));
  style.inset.top = points(20.0F * static_cast<float>(row));
  return style;
}

float initialLeafWidth(std::size_t leafIndex)
{
  return 4.0F + static_cast<float>(leafIndex % 7U);
}

float leafHeight(std::size_t leafIndex)
{
  return 3.0F + static_cast<float>(leafIndex % 5U);
}

struct Pending
{
  NodeHandle parent;
  std::size_t level;
};

struct NestedScene
{
  Scene& scene;
  std::vector<NodeHandle> nodes;
  std::vector<NodeHandle> leaves;

  void grow(NodeHandle rootNode)
  {
    auto pending =
        std::vector<Pending>{Pending{.parent = rootNode, .level = 0U}};
    while (!pending.empty()) {
      const auto current = pending.back();
      pending.pop_back();
      const auto childLevel = current.level + 1U;
      const auto childCount = ROOT_BRANCHING + current.level % BRANCHING_SPAN;
      for (auto index = std::size_t{0}; index < childCount; ++index) {
        const auto created = scene.createNode(NodeKind::rect);
        REQUIRE(created.has_value());
        const auto node = *created;
        if (childLevel == LEAF_LEVEL) {
          const auto leafIndex = leaves.size();
          REQUIRE(scene
                      .setStyle(node, sizedStyle(initialLeafWidth(leafIndex),
                                                 leafHeight(leafIndex)))
                      .has_value());
          leaves.push_back(node);
        }
        else {
          REQUIRE(scene.setStyle(node, containerStyle(childLevel)).has_value());
        }
        REQUIRE(scene.appendChild(current.parent, node).has_value());
        nodes.push_back(node);
        if (childLevel != LEAF_LEVEL) {
          pending.push_back(Pending{.parent = node, .level = childLevel});
        }
      }
    }
  }
};

std::size_t walkAll(const Scene& scene)
{
  auto painted = std::size_t{0};
  scene.forEachInPaintOrder(
      [&painted](NodeHandle, NodeKind, const nacar::Frame&,
                 const std::optional<nacar::Frame>&) { painted += 1; });
  return painted;
}

std::size_t hitAll(const Scene& scene, std::size_t round)
{
  auto hits = std::size_t{0};
  for (auto point = std::size_t{0}; point < POINTS_PER_ROUND; ++point) {
    const auto x = static_cast<float>((round * 31 + point * 17) % 800);
    const auto y = static_cast<float>((point * 29 + round * 3) % 600);
    hits += scene.hitTest(Point{.x = x, .y = y}).has_value() ? 1U : 0U;
  }
  return hits;
}
}

TEST_CASE("the allocation counter sees a heap allocation in this binary",
          "[scene][alloc]")
{
  const auto before = nacar::test::allocationCount();

  const auto block = std::make_unique<std::uint64_t>(1U);
  const std::uint64_t* volatile sink = block.get();

  CHECK(nacar::test::allocationCount() - before >= 1U);
  CHECK(sink == block.get());
}

TEST_CASE("steady-state paint changes, hit tests and paint walks allocate "
          "nothing",
          "[scene][alloc]")
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  auto scene = std::move(*created);
  const auto handles = buildTree(scene);
  REQUIRE(scene.update(VIEWPORT).has_value());
  REQUIRE(scene.hitTest(Point{.x = 1.0F, .y = 1.0F}).has_value());
  REQUIRE(walkAll(scene) == NODE_COUNT + 1U);

  const auto before = nacar::test::allocationCount();
  auto hits = std::size_t{0};
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    const auto node = handles[(round * 13) % handles.size()];
    REQUIRE(scene.setFill(node, Color{.red = 2}).has_value());
    REQUIRE(scene.setVisible(node, round % 2 == 0).has_value());
    REQUIRE(scene.setClipsChildren(node, round % 3 == 0).has_value());
    REQUIRE(scene.update(VIEWPORT).has_value());
    hits += hitAll(scene, round);
    hits += walkAll(scene) > 0U ? 1U : 0U;
  }
  CHECK(hits > 0U);
  CHECK(nacar::test::allocationCount() - before == 0U);
}

TEST_CASE("layout passes on a 2000-node tree allocate nothing, over 300 passes",
          "[scene][alloc][layout]")
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  auto scene = std::move(*created);
  const auto handles = buildTree(scene);
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto before = nacar::test::allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    const auto node = handles[(round * 13) % handles.size()];
    REQUIRE(
        scene
            .setStyle(node, sizedStyle(static_cast<float>(4 + round % 9), 6.0F))
            .has_value());
    REQUIRE(scene.update(VIEWPORT).has_value());
  }
  const auto allocated = nacar::test::allocationCount() - before;
  WARN("allocations during layout passes: " << allocated << " over " << ROUNDS
                                            << " passes");
  CHECK(allocated == 0U);
}

TEST_CASE("layout passes on a nested tree of six levels allocate nothing",
          "[scene][alloc][layout]")
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  auto scene = std::move(*created);
  auto nested = NestedScene{.scene = scene, .nodes = {}, .leaves = {}};
  nested.grow(scene.root());
  const auto firstBefore = nacar::test::allocationCount();
  REQUIRE(scene.update(VIEWPORT).has_value());
  const auto firstUpdate = nacar::test::allocationCount() - firstBefore;
  WARN("allocations in the first update after build: " << firstUpdate);
  CHECK(firstUpdate == 0U);

  const auto before = nacar::test::allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    const auto leafIndex = (round * 37) % nested.leaves.size();
    REQUIRE(scene
                .setStyle(nested.leaves[leafIndex],
                          sizedStyle(static_cast<float>(4 + round % 9),
                                     leafHeight(leafIndex)))
                .has_value());
    REQUIRE(scene.update(VIEWPORT).has_value());
  }
  const auto allocated = nacar::test::allocationCount() - before;
  WARN("allocations during nested layout passes: "
       << allocated << " over " << ROUNDS << " passes, "
       << nested.nodes.size() + 1U << " nodes");
  CHECK(allocated == 0U);
}

TEST_CASE("a worst-case update of scattered nodes allocates nothing",
          "[scene][alloc][damage]")
{
  constexpr auto SCATTERED = std::size_t{40};
  auto created = Scene::create();
  REQUIRE(created.has_value());
  auto scene = std::move(*created);
  auto scattered = std::vector<NodeHandle>{};
  for (auto index = std::size_t{0}; index < SCATTERED; ++index) {
    const auto node = scene.createNode(NodeKind::rect);
    REQUIRE(node.has_value());
    REQUIRE(scene.setStyle(*node, scatteredStyle(index, 0.0F)).has_value());
    REQUIRE(scene.appendChild(scene.root(), *node).has_value());
    scattered.push_back(*node);
  }
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto before = nacar::test::allocationCount();
  for (auto index = std::size_t{0}; index < SCATTERED; ++index) {
    REQUIRE(scene.setStyle(scattered[index], scatteredStyle(index, 10.0F))
                .has_value());
  }
  const auto damage = scene.update(VIEWPORT);
  REQUIRE(damage.has_value());
  CHECK(nacar::test::allocationCount() - before == 0U);
  CHECK(damage->size() <= nacar::scene::MAX_DAMAGE_RECTS);
  CHECK(damage->size() >= 1U);
}
