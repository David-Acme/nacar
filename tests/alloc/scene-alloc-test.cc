#include "allocation-counter.hxx"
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
constexpr auto YOGA_FLEX_LINE_ALLOCATIONS = std::size_t{481};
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

TEST_CASE(
    "layout passes allocate only the flex-line buffers Yoga reserves, 481 over "
    "300 passes",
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
  CHECK(allocated == YOGA_FLEX_LINE_ALLOCATIONS);
}
