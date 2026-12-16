#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/layout/layout-tree.hxx>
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

struct Box
{
  float left = 0.0F;
  float top = 0.0F;
  float width = 0.0F;
  float height = 0.0F;
};

struct Placement
{
  NodeHandle parent{};
  Box box{};
};

Style absoluteAt(const Box& box)
{
  auto style = Style{};
  style.positionType = PositionType::absolute;
  style.width = Length{.unit = LengthUnit::points, .value = box.width};
  style.height = Length{.unit = LengthUnit::points, .value = box.height};
  style.inset.left = Length{.unit = LengthUnit::points, .value = box.left};
  style.inset.top = Length{.unit = LengthUnit::points, .value = box.top};
  return style;
}

NodeHandle addAbsolute(Scene& scene, const Placement& placement)
{
  const auto node = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.setStyle(node, absoluteAt(placement.box)).has_value());
  REQUIRE(scene.appendChild(placement.parent, node).has_value());
  return node;
}

void settle(Scene& scene)
{
  REQUIRE(scene.update(VIEWPORT).has_value());
}

NodeHandle hitAt(const Scene& scene, const nacar::scene::Point& point)
{
  const auto hit = scene.hitTest(point);
  REQUIRE(hit.has_value());
  return hit.value_or(NodeHandle{});
}
}

TEST_CASE("hitTest returns the topmost node, with later siblings and children "
          "above",
          "[scene][hit]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto first = addAbsolute(scene, Placement{.parent = root,
                                                  .box = Box{.left = 0.0F,
                                                             .top = 0.0F,
                                                             .width = 50.0F,
                                                             .height = 50.0F}});
  const auto child = addAbsolute(scene, Placement{.parent = first,
                                                  .box = Box{.left = 0.0F,
                                                             .top = 0.0F,
                                                             .width = 20.0F,
                                                             .height = 20.0F}});
  settle(scene);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 5.0F, .y = 5.0F}) == child);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 30.0F, .y = 30.0F}) == first);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 100.0F, .y = 100.0F}) == root);

  const auto last = addAbsolute(scene, Placement{.parent = root,
                                                 .box = Box{.left = 0.0F,
                                                            .top = 0.0F,
                                                            .width = 50.0F,
                                                            .height = 50.0F}});
  settle(scene);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 5.0F, .y = 5.0F}) == last);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 30.0F, .y = 30.0F}) == last);
  CHECK(!scene.hitTest(nacar::scene::Point{.x = 300.0F, .y = 300.0F})
             .has_value());
}

TEST_CASE("hitTest ignores opacity and skips nodes that are not hit-testable",
          "[scene][hit]")
{
  auto scene = makeScene();
  const auto top = addAbsolute(scene, Placement{.parent = scene.root(),
                                                .box = Box{.left = 0.0F,
                                                           .top = 0.0F,
                                                           .width = 50.0F,
                                                           .height = 50.0F}});
  settle(scene);
  REQUIRE(scene.setOpacity(top, 0.0F).has_value());
  CHECK(hitAt(scene, nacar::scene::Point{.x = 10.0F, .y = 10.0F}) == top);

  REQUIRE(scene.setHitTestable(top, false).has_value());
  CHECK(hitAt(scene, nacar::scene::Point{.x = 10.0F, .y = 10.0F}) ==
        scene.root());
}

TEST_CASE("an invisible node hides its whole subtree from hit tests",
          "[scene][hit]")
{
  auto scene = makeScene();
  const auto parent =
      addAbsolute(scene, Placement{.parent = scene.root(),
                                   .box = Box{.left = 0.0F,
                                              .top = 0.0F,
                                              .width = 50.0F,
                                              .height = 50.0F}});
  const auto child = addAbsolute(scene, Placement{.parent = parent,
                                                  .box = Box{.left = 0.0F,
                                                             .top = 0.0F,
                                                             .width = 20.0F,
                                                             .height = 20.0F}});
  settle(scene);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 5.0F, .y = 5.0F}) == child);

  REQUIRE(scene.setVisible(parent, false).has_value());
  settle(scene);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 5.0F, .y = 5.0F}) ==
        scene.root());

  REQUIRE(scene.setVisible(parent, true).has_value());
  settle(scene);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 5.0F, .y = 5.0F}) == child);
}

TEST_CASE("a clipping ancestor removes the parts of its children outside it",
          "[scene][hit][clip]")
{
  auto scene = makeScene();
  const auto clip = addAbsolute(scene, Placement{.parent = scene.root(),
                                                 .box = Box{.left = 0.0F,
                                                            .top = 0.0F,
                                                            .width = 30.0F,
                                                            .height = 30.0F}});
  REQUIRE(scene.setClipsChildren(clip, true).has_value());
  const auto child =
      addAbsolute(scene, Placement{.parent = clip,
                                   .box = Box{.left = 0.0F,
                                              .top = 0.0F,
                                              .width = 100.0F,
                                              .height = 100.0F}});
  settle(scene);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 10.0F, .y = 10.0F}) == child);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 50.0F, .y = 50.0F}) ==
        scene.root());
}

TEST_CASE("hitTest uses the bounds of the last update", "[scene][hit]")
{
  auto scene = makeScene();
  const auto node = addAbsolute(scene, Placement{.parent = scene.root(),
                                                 .box = Box{.left = 0.0F,
                                                            .top = 0.0F,
                                                            .width = 50.0F,
                                                            .height = 50.0F}});
  settle(scene);

  REQUIRE(scene
              .setStyle(node, absoluteAt(Box{.left = 100.0F,
                                             .top = 100.0F,
                                             .width = 50.0F,
                                             .height = 50.0F}))
              .has_value());
  CHECK(hitAt(scene, nacar::scene::Point{.x = 10.0F, .y = 10.0F}) == node);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 110.0F, .y = 110.0F}) ==
        scene.root());

  settle(scene);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 10.0F, .y = 10.0F}) ==
        scene.root());
  CHECK(hitAt(scene, nacar::scene::Point{.x = 110.0F, .y = 110.0F}) == node);
}

TEST_CASE("forEachInPaintOrder visits visible nodes parent first and skips "
          "hidden subtrees",
          "[scene][paint]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto first = addAbsolute(scene, Placement{.parent = root,
                                                  .box = Box{.left = 0.0F,
                                                             .top = 0.0F,
                                                             .width = 10.0F,
                                                             .height = 10.0F}});
  const auto child = addAbsolute(scene, Placement{.parent = first,
                                                  .box = Box{.left = 0.0F,
                                                             .top = 0.0F,
                                                             .width = 5.0F,
                                                             .height = 5.0F}});
  const auto second =
      addAbsolute(scene, Placement{.parent = root,
                                   .box = Box{.left = 0.0F,
                                              .top = 0.0F,
                                              .width = 10.0F,
                                              .height = 10.0F}});
  const auto hidden =
      addAbsolute(scene, Placement{.parent = root,
                                   .box = Box{.left = 0.0F,
                                              .top = 0.0F,
                                              .width = 10.0F,
                                              .height = 10.0F}});
  addAbsolute(scene, Placement{.parent = hidden,
                               .box = Box{.left = 0.0F,
                                          .top = 0.0F,
                                          .width = 5.0F,
                                          .height = 5.0F}});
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
      addAbsolute(scene, Placement{.parent = scene.root(),
                                   .box = Box{.left = 10.0F,
                                              .top = 10.0F,
                                              .width = 30.0F,
                                              .height = 30.0F}});
  REQUIRE(scene.setClipsChildren(clipper, true).has_value());
  const auto child =
      addAbsolute(scene, Placement{.parent = clipper,
                                   .box = Box{.left = 0.0F,
                                              .top = 0.0F,
                                              .width = 100.0F,
                                              .height = 100.0F}});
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
  const auto frame = seen.value_or(Frame{});
  CHECK(frame.x == 10.0F);
  CHECK(frame.y == 10.0F);
  CHECK(frame.width == 100.0F);
  REQUIRE(clipOfChild.has_value());
  const auto clipFrame = clipOfChild.value_or(Frame{});
  CHECK(clipFrame.x == 10.0F);
  CHECK(clipFrame.width == 30.0F);
  CHECK(clipFrame.height == 30.0F);
}

TEST_CASE("hit testing uses the clip stored by the last update, while the "
          "clipping flag is read live",
          "[scene][hit][clip]")
{
  auto scene = makeScene();
  const auto clip = addAbsolute(scene, Placement{.parent = scene.root(),
                                                 .box = Box{.left = 0.0F,
                                                            .top = 0.0F,
                                                            .width = 50.0F,
                                                            .height = 50.0F}});
  REQUIRE(scene.setClipsChildren(clip, true).has_value());
  const auto child =
      addAbsolute(scene, Placement{.parent = clip,
                                   .box = Box{.left = 0.0F,
                                              .top = 0.0F,
                                              .width = 100.0F,
                                              .height = 100.0F}});
  settle(scene);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 80.0F, .y = 80.0F}) ==
        scene.root());

  REQUIRE(scene.setClipsChildren(clip, false).has_value());
  CHECK(hitAt(scene, nacar::scene::Point{.x = 80.0F, .y = 80.0F}) ==
        scene.root());

  settle(scene);
  CHECK(hitAt(scene, nacar::scene::Point{.x = 80.0F, .y = 80.0F}) == child);
}
