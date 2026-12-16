#include "scene/scene.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <nacar/layout/style.hxx>
#include <optional>
#include <utility>
#include <vector>

using nacar::Frame;
using nacar::Length;
using nacar::LengthUnit;
using nacar::PositionType;
using nacar::Style;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;

namespace
{
constexpr auto VIEWPORT = Viewport{.width = 200.0F, .height = 200.0F};

Scene makeScene()
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  return std::move(*created);
}

NodeHandle makeNode(Scene& scene, NodeKind kind)
{
  auto created = scene.createNode(kind);
  REQUIRE(created.has_value());
  return *created;
}

Style absoluteAt(float left, float top, float width, float height)
{
  auto style = Style{};
  style.positionType = PositionType::absolute;
  style.width = Length{.unit = LengthUnit::points, .value = width};
  style.height = Length{.unit = LengthUnit::points, .value = height};
  style.inset.left = Length{.unit = LengthUnit::points, .value = left};
  style.inset.top = Length{.unit = LengthUnit::points, .value = top};
  return style;
}

NodeHandle addAbsolute(Scene& scene, NodeHandle parent, float left, float top,
                       float width, float height)
{
  const auto node = makeNode(scene, NodeKind::rect);
  REQUIRE(
      scene.setStyle(node, absoluteAt(left, top, width, height)).has_value());
  REQUIRE(scene.appendChild(parent, node).has_value());
  return node;
}

void settle(Scene& scene)
{
  REQUIRE(scene.update(VIEWPORT).has_value());
}

NodeHandle hitAt(const Scene& scene, float x, float y)
{
  const auto hit = scene.hitTest(nacar::scene::Point{.x = x, .y = y});
  REQUIRE(hit.has_value());
  return *hit;
}
}

TEST_CASE("hitTest returns the topmost node, with later siblings and children "
          "above",
          "[scene][hit]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto first = addAbsolute(scene, root, 0.0F, 0.0F, 50.0F, 50.0F);
  const auto child = addAbsolute(scene, first, 0.0F, 0.0F, 20.0F, 20.0F);
  settle(scene);
  CHECK(hitAt(scene, 5.0F, 5.0F) == child);
  CHECK(hitAt(scene, 30.0F, 30.0F) == first);
  CHECK(hitAt(scene, 100.0F, 100.0F) == root);

  const auto last = addAbsolute(scene, root, 0.0F, 0.0F, 50.0F, 50.0F);
  settle(scene);
  CHECK(hitAt(scene, 5.0F, 5.0F) == last);
  CHECK(hitAt(scene, 30.0F, 30.0F) == last);
  CHECK(!scene.hitTest(nacar::scene::Point{.x = 300.0F, .y = 300.0F})
             .has_value());
}

TEST_CASE("hitTest ignores opacity and skips nodes that are not hit-testable",
          "[scene][hit]")
{
  auto scene = makeScene();
  const auto top = addAbsolute(scene, scene.root(), 0.0F, 0.0F, 50.0F, 50.0F);
  settle(scene);
  REQUIRE(scene.setOpacity(top, 0.0F).has_value());
  CHECK(hitAt(scene, 10.0F, 10.0F) == top);

  REQUIRE(scene.setHitTestable(top, false).has_value());
  CHECK(hitAt(scene, 10.0F, 10.0F) == scene.root());
}

TEST_CASE("an invisible node hides its whole subtree from hit tests",
          "[scene][hit]")
{
  auto scene = makeScene();
  const auto parent =
      addAbsolute(scene, scene.root(), 0.0F, 0.0F, 50.0F, 50.0F);
  const auto child = addAbsolute(scene, parent, 0.0F, 0.0F, 20.0F, 20.0F);
  settle(scene);
  CHECK(hitAt(scene, 5.0F, 5.0F) == child);

  REQUIRE(scene.setVisible(parent, false).has_value());
  settle(scene);
  CHECK(hitAt(scene, 5.0F, 5.0F) == scene.root());

  REQUIRE(scene.setVisible(parent, true).has_value());
  settle(scene);
  CHECK(hitAt(scene, 5.0F, 5.0F) == child);
}

TEST_CASE("a clipping ancestor removes the parts of its children outside it",
          "[scene][hit][clip]")
{
  auto scene = makeScene();
  const auto clip = addAbsolute(scene, scene.root(), 0.0F, 0.0F, 30.0F, 30.0F);
  REQUIRE(scene.setClipsChildren(clip, true).has_value());
  const auto child = addAbsolute(scene, clip, 0.0F, 0.0F, 100.0F, 100.0F);
  settle(scene);
  CHECK(hitAt(scene, 10.0F, 10.0F) == child);
  CHECK(hitAt(scene, 50.0F, 50.0F) == scene.root());
}

TEST_CASE("hitTest uses the bounds of the last update", "[scene][hit]")
{
  auto scene = makeScene();
  const auto node = addAbsolute(scene, scene.root(), 0.0F, 0.0F, 50.0F, 50.0F);
  settle(scene);

  REQUIRE(scene.setStyle(node, absoluteAt(100.0F, 100.0F, 50.0F, 50.0F))
              .has_value());
  CHECK(hitAt(scene, 10.0F, 10.0F) == node);
  CHECK(hitAt(scene, 110.0F, 110.0F) == scene.root());

  settle(scene);
  CHECK(hitAt(scene, 10.0F, 10.0F) == scene.root());
  CHECK(hitAt(scene, 110.0F, 110.0F) == node);
}

TEST_CASE("forEachInPaintOrder visits visible nodes parent first and skips "
          "hidden subtrees",
          "[scene][paint]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto first = addAbsolute(scene, root, 0.0F, 0.0F, 10.0F, 10.0F);
  const auto child = addAbsolute(scene, first, 0.0F, 0.0F, 5.0F, 5.0F);
  const auto second = addAbsolute(scene, root, 0.0F, 0.0F, 10.0F, 10.0F);
  const auto hidden = addAbsolute(scene, root, 0.0F, 0.0F, 10.0F, 10.0F);
  addAbsolute(scene, hidden, 0.0F, 0.0F, 5.0F, 5.0F);
  REQUIRE(scene.setVisible(hidden, false).has_value());
  settle(scene);

  auto visited = std::vector<NodeHandle>{};
  scene.forEachInPaintOrder(
      [&visited](NodeHandle node, NodeKind, const Frame&,
                 const std::optional<Frame>&) { visited.push_back(node); });
  CHECK(visited == std::vector<NodeHandle>{root, first, child, second});
}

TEST_CASE("forEachInPaintOrder passes the absolute bounds and the effective "
          "clip",
          "[scene][paint][clip]")
{
  auto scene = makeScene();
  const auto clipper =
      addAbsolute(scene, scene.root(), 10.0F, 10.0F, 30.0F, 30.0F);
  REQUIRE(scene.setClipsChildren(clipper, true).has_value());
  const auto child = addAbsolute(scene, clipper, 0.0F, 0.0F, 100.0F, 100.0F);
  REQUIRE(scene.setFill(child, Color{.red = 1}).has_value());
  settle(scene);

  auto seen = std::optional<Frame>{};
  auto clipOfChild = std::optional<Frame>{};
  scene.forEachInPaintOrder([&](NodeHandle node, NodeKind kind,
                                const Frame& bounds,
                                const std::optional<Frame>& clip) {
    if (node == child) {
      seen = bounds;
      CHECK(kind == NodeKind::rect);
      clipOfChild = clip;
    }
  });
  REQUIRE(seen.has_value());
  CHECK(seen->x == 10.0F);
  CHECK(seen->y == 10.0F);
  CHECK(seen->width == 100.0F);
  REQUIRE(clipOfChild.has_value());
  CHECK(clipOfChild->x == 10.0F);
  CHECK(clipOfChild->width == 30.0F);
  CHECK(clipOfChild->height == 30.0F);
}
