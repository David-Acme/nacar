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

struct Placement
{
  NodeHandle parent{};
  NodeKind kind = NodeKind::rect;
  nacar::Frame box{};
};

NodeHandle place(Scene& scene, const Placement& placement)
{
  auto created = scene.createNode(placement.kind);
  REQUIRE(created.has_value());
  REQUIRE(scene.setStyle(*created, boxStyle(placement.box)).has_value());
  REQUIRE(scene.appendChild(placement.parent, *created).has_value());
  return *created;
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
  const auto parent =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::rect,
                      .box = {.x = 0, .y = 0, .width = 40, .height = 40}});
  const auto child =
      place(scene, Placement{.parent = parent,
                             .kind = NodeKind::rect,
                             .box = {.x = 2, .y = 2, .width = 8, .height = 8}});
  const auto grandchild =
      place(scene, Placement{.parent = child,
                             .kind = NodeKind::rect,
                             .box = {.x = 3, .y = 3, .width = 2, .height = 2}});
  const auto later =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::rect,
                      .box = {.x = 30, .y = 30, .width = 10, .height = 10}});
  REQUIRE(scene.setFill(parent, opaque(1)).has_value());
  REQUIRE(scene.setFill(child, opaque(2)).has_value());
  REQUIRE(scene.setFill(grandchild, opaque(3)).has_value());
  REQUIRE(scene.setFill(later, opaque(4)).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  REQUIRE(builder.list().order.size() == 4U);
  CHECK(sameBox(boxOfRect(builder, 0),
                {.x = 0, .y = 0, .width = 40, .height = 40}));
  CHECK(sameBox(boxOfRect(builder, 1),
                {.x = 2, .y = 2, .width = 8, .height = 8}));
  CHECK(sameBox(boxOfRect(builder, 2),
                {.x = 5, .y = 5, .width = 2, .height = 2}));
  CHECK(sameBox(boxOfRect(builder, 3),
                {.x = 30, .y = 30, .width = 10, .height = 10}));
  CHECK(builder.counters().rects == 4U);
  CHECK(builder.counters().visited == 5U);
}

TEST_CASE("a node outside the viewport, empty, or fully outside its clipping "
          "parent is culled, and a partly clipped child is kept",
          "[frame][display-list][culling]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto outside =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::rect,
                      .box = {.x = 150, .y = 10, .width = 20, .height = 20}});
  const auto clipper =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::rect,
                      .box = {.x = 10, .y = 10, .width = 20, .height = 20}});
  const auto beyondClip =
      place(scene,
            Placement{.parent = clipper,
                      .kind = NodeKind::rect,
                      .box = {.x = 30, .y = 30, .width = 10, .height = 10}});
  const auto inClip =
      place(scene,
            Placement{.parent = clipper,
                      .kind = NodeKind::rect,
                      .box = {.x = 15, .y = 15, .width = 10, .height = 10}});
  place(scene, Placement{.parent = root,
                         .kind = NodeKind::rect,
                         .box = {.x = 0, .y = 0, .width = 0, .height = 0}});
  REQUIRE(scene.setFill(outside, opaque(1)).has_value());
  REQUIRE(scene.setFill(beyondClip, opaque(2)).has_value());
  REQUIRE(scene.setFill(inClip, opaque(3)).has_value());
  REQUIRE(scene.setClipsChildren(clipper, true).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  CHECK(builder.counters().rects == 2U);
  CHECK(builder.counters().culled == 3U);
  REQUIRE(builder.list().order.size() == 2U);
  CHECK(sameBox(boxOfRect(builder, 0),
                {.x = 10, .y = 10, .width = 20, .height = 20}));
  CHECK(sameBox(boxOfRect(builder, 1),
                {.x = 25, .y = 25, .width = 10, .height = 10}));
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
      place(scene,
            Placement{.parent = scene.root(),
                      .kind = NodeKind::rect,
                      .box = {.x = 90, .y = 70, .width = 20, .height = 20}});
  REQUIRE(scene.setFill(node, opaque(9)).has_value());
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
      place(scene,
            Placement{.parent = scene.root(),
                      .kind = NodeKind::group,
                      .box = {.x = 0, .y = 0, .width = 40, .height = 40}});
  REQUIRE(scene.setClipsChildren(outer, true).has_value());
  const auto inner =
      place(scene,
            Placement{.parent = outer,
                      .kind = NodeKind::group,
                      .box = {.x = 0, .y = 0, .width = 60, .height = 60}});
  REQUIRE(scene.setClipsChildren(inner, true).has_value());
  const auto child =
      place(scene,
            Placement{.parent = inner,
                      .kind = NodeKind::rect,
                      .box = {.x = 10, .y = 10, .width = 50, .height = 50}});
  REQUIRE(scene.setFill(child, opaque(7)).has_value());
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
  const auto outer =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::group,
                      .box = {.x = 0, .y = 0, .width = 50, .height = 50}});
  const auto inner =
      place(scene,
            Placement{.parent = outer,
                      .kind = NodeKind::rect,
                      .box = {.x = 0, .y = 0, .width = 20, .height = 20}});
  const auto deeper =
      place(scene,
            Placement{.parent = inner,
                      .kind = NodeKind::rect,
                      .box = {.x = 0, .y = 0, .width = 10, .height = 10}});
  REQUIRE(scene.setOpacity(outer, 0.5F).has_value());
  REQUIRE(scene.setOpacity(inner, 0.5F).has_value());
  REQUIRE(
      scene.setFill(inner, Color{.red = 1, .green = 2, .blue = 3, .alpha = 255})
          .has_value());
  REQUIRE(
      scene
          .setFill(deeper, Color{.red = 1, .green = 2, .blue = 3, .alpha = 200})
          .has_value());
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
  const auto hidden =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::rect,
                      .box = {.x = 0, .y = 0, .width = 20, .height = 20}});
  const auto first =
      place(scene, Placement{.parent = hidden,
                             .kind = NodeKind::rect,
                             .box = {.x = 0, .y = 0, .width = 5, .height = 5}});
  place(scene, Placement{.parent = first,
                         .kind = NodeKind::text,
                         .box = {.x = 0, .y = 0, .width = 2, .height = 2}});
  place(scene, Placement{.parent = hidden,
                         .kind = NodeKind::rect,
                         .box = {.x = 5, .y = 5, .width = 5, .height = 5}});
  const auto shown =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::rect,
                      .box = {.x = 40, .y = 40, .width = 10, .height = 10}});
  REQUIRE(scene.setFill(hidden, opaque(1)).has_value());
  REQUIRE(scene.setFill(first, opaque(2)).has_value());
  REQUIRE(scene.setFill(shown, opaque(3)).has_value());
  REQUIRE(scene.setOpacity(hidden, 0.0F).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  CHECK(builder.counters().rects == 1U);
  CHECK(builder.counters().textSkipped == 0U);
  CHECK(builder.counters().visited == 3U);
  REQUIRE(builder.list().order.size() == 1U);
  CHECK(sameBox(boxOfRect(builder, 0),
                {.x = 40, .y = 40, .width = 10, .height = 10}));
}

TEST_CASE("an invisible node hides its whole subtree from the display list",
          "[frame][display-list][visibility]")
{
  auto scene = makeScene();
  const auto root = scene.root();
  const auto hidden =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::rect,
                      .box = {.x = 0, .y = 0, .width = 20, .height = 20}});
  const auto child =
      place(scene, Placement{.parent = hidden,
                             .kind = NodeKind::rect,
                             .box = {.x = 2, .y = 2, .width = 5, .height = 5}});
  REQUIRE(scene.setFill(hidden, opaque(1)).has_value());
  REQUIRE(scene.setFill(child, opaque(2)).has_value());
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
  const auto text =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::text,
                      .box = {.x = 1, .y = 1, .width = 10, .height = 10}});
  const auto image =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::image,
                      .box = {.x = 20, .y = 1, .width = 10, .height = 10}});
  const auto offscreen =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::text,
                      .box = {.x = 200, .y = 1, .width = 5, .height = 5}});
  REQUIRE(scene.setResource(text, 7U).has_value());
  REQUIRE(scene.setResource(image, 8U).has_value());
  REQUIRE(scene.setResource(offscreen, 9U).has_value());
  REQUIRE(scene.setFill(text, opaque(1)).has_value());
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
  place(scene, Placement{.parent = root,
                         .kind = NodeKind::group,
                         .box = {.x = 0, .y = 0, .width = 10, .height = 10}});
  const auto cornered =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::group,
                      .box = {.x = 10, .y = 0, .width = 10, .height = 10}});
  const auto bordered =
      place(scene,
            Placement{.parent = root,
                      .kind = NodeKind::group,
                      .box = {.x = 20, .y = 0, .width = 10, .height = 10}});
  place(scene, Placement{.parent = root,
                         .kind = NodeKind::rect,
                         .box = {.x = 30, .y = 0, .width = 10, .height = 10}});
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
  const auto node =
      place(scene,
            Placement{.parent = scene.root(),
                      .kind = NodeKind::rect,
                      .box = {.x = 0, .y = 0, .width = 10, .height = 10}});
  REQUIRE(scene.setFill(node, opaque(1)).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  CHECK(builder.list().rects.size() == 1U);
  CHECK(builder.list().order.size() == 1U);
  CHECK(builder.counters().rects == 1U);
  CHECK(builder.counters().visited == 2U);
}
