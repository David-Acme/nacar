#include "frame/display-list-builder.hxx"
#include "render/display-list.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <utility>

namespace
{
using nacar::frame::DisplayListBuilder;
using nacar::scene::Border;
using nacar::scene::Color;
using nacar::scene::Corners;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;

constexpr auto VIEWPORT = Viewport{.width = 100.0F, .height = 80.0F};

nacar::Style boxStyle(nacar::Frame box)
{
  auto style = nacar::Style{};
  style.positionType = nacar::PositionType::absolute;
  style.inset.left =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = box.x};
  style.inset.top =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = box.y};
  style.width =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = box.width};
  style.height =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = box.height};
  return style;
}

Scene makeScene()
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  return std::move(*created);
}

NodeHandle place(Scene& scene, NodeHandle parent, NodeKind kind,
                 nacar::Frame box)
{
  auto created = scene.createNode(kind);
  REQUIRE(created.has_value());
  REQUIRE(scene.setStyle(*created, boxStyle(box)).has_value());
  REQUIRE(scene.appendChild(parent, *created).has_value());
  return *created;
}

void fill(Scene& scene, NodeHandle node, Color colour)
{
  REQUIRE(scene.setFill(node, colour).has_value());
}

Color opaque(std::uint8_t red)
{
  return Color{.red = red, .green = 0, .blue = 0, .alpha = 255};
}

nacar::Frame boxOfRect(const nacar::frame::DisplayListBuilder& builder,
                       std::size_t position)
{
  const auto& ref = builder.list().order[position];
  const auto& box = builder.list().rects[ref.index].shape.box;
  return nacar::Frame{.x = box.x,
                      .y = box.y,
                      .width = box.width,
                      .height = box.height};
}

bool sameBox(nacar::Frame first, nacar::Frame second)
{
  return first.x == second.x && first.y == second.y &&
         first.width == second.width && first.height == second.height;
}
}

TEST_CASE("paint order is pre-order: a parent precedes its children and a "
          "later sibling follows the earlier sibling's subtree",
          "[frame][display-list]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto parent = place(scene, root, NodeKind::rect, {0, 0, 40, 40});
  const auto child = place(scene, parent, NodeKind::rect, {2, 2, 8, 8});
  const auto grandchild = place(scene, child, NodeKind::rect, {3, 3, 2, 2});
  const auto later = place(scene, root, NodeKind::rect, {30, 30, 10, 10});
  fill(scene, parent, opaque(1));
  fill(scene, child, opaque(2));
  fill(scene, grandchild, opaque(3));
  fill(scene, later, opaque(4));
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  REQUIRE(builder.list().order.size() == 4U);
  CHECK(sameBox(boxOfRect(builder, 0), {0, 0, 40, 40}));
  CHECK(sameBox(boxOfRect(builder, 1), {2, 2, 8, 8}));
  CHECK(sameBox(boxOfRect(builder, 2), {5, 5, 2, 2}));
  CHECK(sameBox(boxOfRect(builder, 3), {30, 30, 10, 10}));
  CHECK(builder.counters().rects == 4U);
  CHECK(builder.counters().visited == 5U);
}

TEST_CASE("a node outside the viewport, empty, or fully outside its clipping "
          "parent is culled, and a partly clipped child is kept",
          "[frame][display-list][culling]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto outside = place(scene, root, NodeKind::rect, {150, 10, 20, 20});
  const auto clipper = place(scene, root, NodeKind::rect, {10, 10, 20, 20});
  const auto beyondClip =
      place(scene, clipper, NodeKind::rect, {30, 30, 10, 10});
  const auto inClip = place(scene, clipper, NodeKind::rect, {15, 15, 10, 10});
  place(scene, root, NodeKind::rect, {0, 0, 0, 0});
  fill(scene, outside, opaque(1));
  fill(scene, beyondClip, opaque(2));
  fill(scene, inClip, opaque(3));
  REQUIRE(scene.setClipsChildren(clipper, true).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  CHECK(builder.counters().rects == 2U);
  CHECK(builder.counters().culled == 3U);
  REQUIRE(builder.list().order.size() == 2U);
  CHECK(sameBox(boxOfRect(builder, 0), {10, 10, 20, 20}));
  CHECK(sameBox(boxOfRect(builder, 1), {25, 25, 10, 10}));
  const auto& inClipClip = builder.list().rects[1].clip.box;
  CHECK(inClipClip.x == 10.0F);
  CHECK(inClipClip.y == 10.0F);
  CHECK(inClipClip.width == 20.0F);
  CHECK(inClipClip.height == 20.0F);
}

TEST_CASE("the viewport is the root clip of every record, so a node half "
          "outside it is clipped to the viewport",
          "[frame][display-list][culling]")
{
  auto scene = makeScene();
  const auto node =
      place(scene, scene.root(), NodeKind::rect, {90, 70, 20, 20});
  fill(scene, node, opaque(9));
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  REQUIRE(builder.list().rects.size() == 1U);
  const auto& clip = builder.list().rects[0].clip.box;
  CHECK(clip.x == 0.0F);
  CHECK(clip.y == 0.0F);
  CHECK(clip.width == 100.0F);
  CHECK(clip.height == 80.0F);
  CHECK(builder.list().rects[0].shape.box.width == 20.0F);
}

TEST_CASE("nested clipping parents intersect their clips, so a child is "
          "clipped to the smallest ancestor clip",
          "[frame][display-list][clip]")
{
  auto scene = makeScene();
  const auto outer =
      place(scene, scene.root(), NodeKind::group, {0, 0, 40, 40});
  REQUIRE(scene.setClipsChildren(outer, true).has_value());
  const auto inner = place(scene, outer, NodeKind::group, {0, 0, 60, 60});
  REQUIRE(scene.setClipsChildren(inner, true).has_value());
  const auto child = place(scene, inner, NodeKind::rect, {10, 10, 50, 50});
  fill(scene, child, opaque(7));
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  REQUIRE(builder.list().rects.size() == 1U);
  const auto& clip = builder.list().rects[0].clip.box;
  CHECK(clip.x == 0.0F);
  CHECK(clip.y == 0.0F);
  CHECK(clip.width == 40.0F);
  CHECK(clip.height == 40.0F);
}

TEST_CASE("opacity multiplies down the tree and scales the colour alpha",
          "[frame][display-list][opacity]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto outer = place(scene, root, NodeKind::group, {0, 0, 50, 50});
  const auto inner = place(scene, outer, NodeKind::rect, {0, 0, 20, 20});
  const auto deeper = place(scene, inner, NodeKind::rect, {0, 0, 10, 10});
  REQUIRE(scene.setOpacity(outer, 0.5F).has_value());
  REQUIRE(scene.setOpacity(inner, 0.5F).has_value());
  fill(scene, inner, Color{.red = 1, .green = 2, .blue = 3, .alpha = 255});
  fill(scene, deeper, Color{.red = 1, .green = 2, .blue = 3, .alpha = 200});
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  REQUIRE(builder.list().rects.size() == 2U);
  CHECK(builder.list().rects[0].fill.color.alpha == 64U);
  CHECK(builder.list().rects[0].fill.color.red == 1U);
  CHECK(builder.list().rects[0].fill.color.green == 2U);
  CHECK(builder.list().rects[0].fill.color.blue == 3U);
  CHECK(builder.list().rects[1].fill.color.alpha == 50U);
}

TEST_CASE("a node with effective opacity zero is skipped with its subtree",
          "[frame][display-list][opacity]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto hidden = place(scene, root, NodeKind::rect, {0, 0, 20, 20});
  const auto first = place(scene, hidden, NodeKind::rect, {0, 0, 5, 5});
  place(scene, first, NodeKind::text, {0, 0, 2, 2});
  place(scene, hidden, NodeKind::rect, {5, 5, 5, 5});
  const auto shown = place(scene, root, NodeKind::rect, {40, 40, 10, 10});
  fill(scene, hidden, opaque(1));
  fill(scene, first, opaque(2));
  fill(scene, shown, opaque(3));
  REQUIRE(scene.setOpacity(hidden, 0.0F).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  CHECK(builder.counters().rects == 1U);
  CHECK(builder.counters().textSkipped == 0U);
  CHECK(builder.counters().visited == 3U);
  REQUIRE(builder.list().order.size() == 1U);
  CHECK(sameBox(boxOfRect(builder, 0), {40, 40, 10, 10}));
}

TEST_CASE("an invisible node hides its whole subtree from the display list",
          "[frame][display-list][visibility]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto hidden = place(scene, root, NodeKind::rect, {0, 0, 20, 20});
  const auto child = place(scene, hidden, NodeKind::rect, {2, 2, 5, 5});
  fill(scene, hidden, opaque(1));
  fill(scene, child, opaque(2));
  REQUIRE(scene.setVisible(hidden, false).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  CHECK(builder.list().rects.empty());
  CHECK(builder.list().order.empty());
  CHECK(builder.counters().visited == 2U);
  CHECK(builder.counters().rects == 0U);
}

TEST_CASE("text and image nodes are skipped and counted, not built",
          "[frame][display-list][not-built]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto text = place(scene, root, NodeKind::text, {1, 1, 10, 10});
  const auto image = place(scene, root, NodeKind::image, {20, 1, 10, 10});
  const auto offscreen = place(scene, root, NodeKind::text, {200, 1, 5, 5});
  REQUIRE(scene.setResource(text, 7U).has_value());
  REQUIRE(scene.setResource(image, 8U).has_value());
  REQUIRE(scene.setResource(offscreen, 9U).has_value());
  fill(scene, text, opaque(1));
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  CHECK(builder.list().rects.empty());
  CHECK(builder.counters().textSkipped == 1U);
  CHECK(builder.counters().imageSkipped == 1U);
  CHECK(builder.counters().culled == 1U);
  CHECK(builder.counters().rects == 0U);
}

TEST_CASE("groups without paint emit nothing, groups with a corner or border "
          "and rect nodes without a fill emit records",
          "[frame][display-list][kinds]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  place(scene, root, NodeKind::group, {0, 0, 10, 10});
  const auto cornered = place(scene, root, NodeKind::group, {10, 0, 10, 10});
  const auto bordered = place(scene, root, NodeKind::group, {20, 0, 10, 10});
  place(scene, root, NodeKind::rect, {30, 0, 10, 10});
  REQUIRE(scene.setCorners(cornered, Corners{.topLeft = 3.0F}).has_value());
  REQUIRE(
      scene
          .setBorder(bordered, Border{.width = 2.0F,
                                      .colour = Color{.red = 5, .alpha = 128}})
          .has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  REQUIRE(builder.list().rects.size() == 3U);
  CHECK(builder.counters().visited == 5U);
  CHECK(builder.list().rects[0].shape.radii.topLeft == 3.0F);
  CHECK(builder.list().rects[0].fill.color.alpha == 0U);
  CHECK(builder.list().rects[1].borderWidth == 2.0F);
  CHECK(builder.list().rects[1].borderColor.red == 5U);
  CHECK(builder.list().rects[1].borderColor.alpha == 128U);
  CHECK(builder.list().rects[2].fill.color.alpha == 0U);
  CHECK(builder.list().rects[2].borderWidth == 0.0F);
}

TEST_CASE("the builder resets its counters and list on every build",
          "[frame][display-list]")
{
  auto scene = makeScene();
  const auto node = place(scene, scene.root(), NodeKind::rect, {0, 0, 10, 10});
  fill(scene, node, opaque(1));
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  CHECK(builder.list().rects.size() == 1U);
  CHECK(builder.list().order.size() == 1U);
  CHECK(builder.counters().rects == 1U);
  CHECK(builder.counters().visited == 2U);
}
