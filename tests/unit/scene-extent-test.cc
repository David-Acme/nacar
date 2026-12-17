#include "scene/scene-errors.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <span>
#include <utility>
#include <vector>

namespace
{
using nacar::Frame;
using nacar::Length;
using nacar::LengthUnit;
using nacar::PositionType;
using nacar::Style;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::PaintExtent;
using nacar::scene::Scene;
using nacar::scene::Viewport;

constexpr auto VIEWPORT = Viewport{.width = 200.0F, .height = 100.0F};

struct Ink
{
  Frame local{};
  std::size_t calls = 0;
  bool fails = false;
};

nacar::Result<Frame> inkOf(void* context,
                           const nacar::scene::PaintExtentRequest&)
{
  auto* ink = static_cast<Ink*>(context);
  ink->calls += 1;
  if (ink->fails) {
    return nacar::fail(nacar::scene_errors::INVALID_VALUE);
  }
  return ink->local;
}

PaintExtent extentOf(Ink& ink)
{
  return PaintExtent{.callback = inkOf, .context = &ink};
}

Length points(float value)
{
  return Length{.unit = LengthUnit::points, .value = value};
}

Style boxStyle(Frame box)
{
  auto style = Style{};
  style.positionType = PositionType::absolute;
  style.inset.left = points(box.x);
  style.inset.top = points(box.y);
  style.width = points(box.width);
  style.height = points(box.height);
  return style;
}

std::vector<Frame> damageOf(Scene& scene);

Scene makeScene()
{
  auto scene = std::move(*Scene::create());
  damageOf(scene);
  return scene;
}

struct PlacedNode
{
  Scene& tree;
  NodeHandle parent;
  NodeKind kind{};
  Frame box;
};

NodeHandle addPlaced(const PlacedNode& node)
{
  const auto& [tree, parent, kind, box] = node;
  auto created = tree.createNode(kind);
  REQUIRE(created.has_value());
  REQUIRE(tree.setStyle(*created, boxStyle(box)).has_value());
  REQUIRE(tree.appendChild(parent, *created).has_value());
  return *created;
}

std::vector<Frame> damageOf(Scene& scene)
{
  const auto damage = scene.update(VIEWPORT);
  REQUIRE(damage.has_value());
  return {damage->begin(), damage->end()};
}

struct ExpectedFrame
{
  float x;
  float y;
  float width;
  float height;
};

void expectFrame(const Frame& actual, const ExpectedFrame& expected)
{
  CHECK(actual.x == expected.x);
  CHECK(actual.y == expected.y);
  CHECK(actual.width == expected.width);
  CHECK(actual.height == expected.height);
}
}

TEST_CASE("a text node with an extent damages its ink, not its frame",
          "[scene][extent]")
{
  auto scene = makeScene();
  const auto text = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 20, .y = 10, .width = 40, .height = 20}});
  auto ink = Ink{.local = Frame{.x = 2, .y = 3, .width = 10, .height = 4}};
  REQUIRE(scene.setPaintExtent(text, extentOf(ink)).has_value());

  const auto damage = damageOf(scene);
  REQUIRE(damage.size() == 1U);
  expectFrame(damage[0],
              ExpectedFrame{.x = 22, .y = 13, .width = 10, .height = 4});
  CHECK(ink.calls == 1U);
}

TEST_CASE("a text node without an extent still damages its frame",
          "[scene][extent]")
{
  auto scene = makeScene();
  addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 20, .y = 10, .width = 40, .height = 20}});
  const auto damage = damageOf(scene);
  REQUIRE(damage.size() == 1U);
  expectFrame(damage[0],
              ExpectedFrame{.x = 20, .y = 10, .width = 40, .height = 20});
}

TEST_CASE("a colour change damages the ink once and reads the extent again",
          "[scene][extent]")
{
  auto scene = makeScene();
  const auto text = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 20, .y = 10, .width = 40, .height = 20}});
  auto ink = Ink{.local = Frame{.x = 2, .y = 3, .width = 10, .height = 4}};
  REQUIRE(scene.setPaintExtent(text, extentOf(ink)).has_value());
  damageOf(scene);

  REQUIRE(scene.setFill(text, Color{.red = 9, .alpha = 255}).has_value());
  const auto damage = damageOf(scene);
  REQUIRE(damage.size() == 1U);
  expectFrame(damage[0],
              ExpectedFrame{.x = 22, .y = 13, .width = 10, .height = 4});
  CHECK(ink.calls == 2U);
}

TEST_CASE("changing the ink damages the union of the old and new ink",
          "[scene][extent]")
{
  auto scene = makeScene();
  const auto text = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 20, .y = 10, .width = 40, .height = 20}});
  auto ink = Ink{.local = Frame{.x = 2, .y = 3, .width = 10, .height = 4}};
  REQUIRE(scene.setPaintExtent(text, extentOf(ink)).has_value());
  damageOf(scene);

  ink.local = Frame{.x = 5, .y = 6, .width = 8, .height = 2};
  REQUIRE(scene.setFill(text, Color{.red = 9, .alpha = 255}).has_value());
  const auto damage = damageOf(scene);
  REQUIRE(damage.size() == 1U);
  expectFrame(damage[0],
              ExpectedFrame{.x = 22, .y = 13, .width = 11, .height = 5});
}

TEST_CASE("a move damages the old and the new ink and only translates the "
          "cached extent",
          "[scene][extent]")
{
  auto scene = makeScene();
  const auto text = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 20, .y = 10, .width = 40, .height = 20}});
  auto ink = Ink{.local = Frame{.x = 2, .y = 3, .width = 10, .height = 4}};
  REQUIRE(scene.setPaintExtent(text, extentOf(ink)).has_value());
  damageOf(scene);
  const auto calls = ink.calls;

  REQUIRE(
      scene
          .setStyle(text,
                    boxStyle(
                        Frame{.x = 100, .y = 50, .width = 40, .height = 20}))
          .has_value());
  const auto damage = damageOf(scene);
  REQUIRE(damage.size() == 2U);
  expectFrame(damage[0],
              ExpectedFrame{.x = 22, .y = 13, .width = 10, .height = 4});
  expectFrame(damage[1],
              ExpectedFrame{.x = 102, .y = 53, .width = 10, .height = 4});
  CHECK(ink.calls == calls);
}

TEST_CASE("a resize reads the extent again, and an update with nothing dirty "
          "reads it not at all",
          "[scene][extent]")
{
  auto scene = makeScene();
  const auto text = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 20, .y = 10, .width = 40, .height = 20}});
  auto ink = Ink{.local = Frame{.x = 2, .y = 3, .width = 10, .height = 4}};
  REQUIRE(scene.setPaintExtent(text, extentOf(ink)).has_value());
  damageOf(scene);
  CHECK(ink.calls == 1U);

  CHECK(damageOf(scene).empty());
  CHECK(ink.calls == 1U);

  REQUIRE(scene
              .setStyle(text,
                        boxStyle(
                            Frame{.x = 20, .y = 10, .width = 60, .height = 20}))
              .has_value());
  damageOf(scene);
  CHECK(ink.calls == 2U);
}

TEST_CASE("an empty extent damages nothing", "[scene][extent]")
{
  auto scene = makeScene();
  const auto text = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 20, .y = 10, .width = 40, .height = 20}});
  auto ink = Ink{};
  REQUIRE(scene.setPaintExtent(text, extentOf(ink)).has_value());
  CHECK(damageOf(scene).empty());
}

TEST_CASE("an ancestor's clip limits the damaged ink", "[scene][extent]")
{
  auto scene = makeScene();
  const auto parent = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::group,
                 .box = Frame{.x = 0, .y = 0, .width = 20, .height = 10}});
  REQUIRE(scene.setClipsChildren(parent, true).has_value());
  damageOf(scene);

  const auto text = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = parent,
                 .kind = NodeKind::text,
                 .box = Frame{.x = 15, .y = 5, .width = 40, .height = 20}});
  auto ink = Ink{.local = Frame{.x = 0, .y = 0, .width = 10, .height = 10}};
  REQUIRE(scene.setPaintExtent(text, extentOf(ink)).has_value());

  const auto damage = damageOf(scene);
  REQUIRE(damage.size() == 1U);
  expectFrame(damage[0],
              ExpectedFrame{.x = 15, .y = 5, .width = 5, .height = 5});
}

TEST_CASE("removing a text node damages its ink", "[scene][extent]")
{
  auto scene = makeScene();
  const auto text = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 20, .y = 10, .width = 40, .height = 20}});
  auto ink = Ink{.local = Frame{.x = 2, .y = 3, .width = 10, .height = 4}};
  REQUIRE(scene.setPaintExtent(text, extentOf(ink)).has_value());
  damageOf(scene);

  REQUIRE(scene.removeSubtree(text).has_value());
  const auto damage = damageOf(scene);
  REQUIRE(damage.size() == 1U);
  expectFrame(damage[0],
              ExpectedFrame{.x = 22, .y = 13, .width = 10, .height = 4});
}

TEST_CASE("only text nodes take an extent, and the function must exist",
          "[scene][extent]")
{
  auto scene = makeScene();
  const auto group = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::group,
                 .box = Frame{.x = 0, .y = 0, .width = 5, .height = 5}});
  const auto text = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 0, .y = 0, .width = 5, .height = 5}});
  auto ink = Ink{};

  const auto onGroup = scene.setPaintExtent(group, extentOf(ink));
  REQUIRE_FALSE(onGroup.has_value());
  CHECK(nacar::is(onGroup.error(), nacar::scene_errors::WRONG_KIND));

  const auto empty = scene.setPaintExtent(text, PaintExtent{});
  REQUIRE_FALSE(empty.has_value());
  CHECK(nacar::is(empty.error(), nacar::scene_errors::INVALID_EXTENT));
}

TEST_CASE("an extent that fails or is not finite fails the update",
          "[scene][extent]")
{
  auto scene = makeScene();
  const auto text = addPlaced(
      PlacedNode{.tree = scene,
                 .parent = scene.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 20, .y = 10, .width = 40, .height = 20}});
  auto ink = Ink{.fails = true};
  REQUIRE(scene.setPaintExtent(text, extentOf(ink)).has_value());
  const auto failed = scene.update(VIEWPORT);
  REQUIRE_FALSE(failed.has_value());
  CHECK(nacar::is(failed.error(), nacar::scene_errors::INVALID_VALUE));

  auto other = makeScene();
  const auto node = addPlaced(
      PlacedNode{.tree = other,
                 .parent = other.root(),
                 .kind = NodeKind::text,
                 .box = Frame{.x = 0, .y = 0, .width = 5, .height = 5}});
  auto infinite =
      Ink{.local = Frame{.x = 0,
                         .y = 0,
                         .width = std::numeric_limits<float>::infinity(),
                         .height = 2}};
  REQUIRE(other.setPaintExtent(node, extentOf(infinite)).has_value());
  const auto bad = other.update(VIEWPORT);
  REQUIRE_FALSE(bad.has_value());
  CHECK(nacar::is(bad.error(), nacar::scene_errors::INVALID_EXTENT));
}
