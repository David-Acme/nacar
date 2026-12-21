#include "scene/damage.hxx"
#include "scene/geometry.hxx"
#include "scene/scene-errors.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_message.hpp>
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

using nacar::Frame;
using nacar::Length;
using nacar::LengthUnit;
using nacar::PositionType;
using nacar::Style;
using nacar::scene::Border;
using nacar::scene::Color;
using nacar::scene::Corners;
using nacar::scene::NodeHandle;
using nacar::scene::NodeInfo;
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

Style sizedStyle(float width, float height)
{
  auto style = Style{};
  style.width = Length{.unit = LengthUnit::points, .value = width};
  style.height = Length{.unit = LengthUnit::points, .value = height};
  return style;
}

struct Sized
{
  NodeHandle parent{};
  float width = 0.0F;
  float height = 0.0F;
};

NodeHandle makeSized(Scene& scene, const Sized& sized)
{
  const auto node = makeNode(scene, NodeKind::rect);
  REQUIRE(
      scene.setStyle(node, sizedStyle(sized.width, sized.height)).has_value());
  REQUIRE(scene.appendChild(sized.parent, node).has_value());
  return node;
}

struct Placement
{
  NodeHandle parent{};
  float x = 0.0F;
  float y = 0.0F;
  float width = 0.0F;
  float height = 0.0F;
};

NodeHandle placed(Scene& scene, const Placement& placement)
{
  auto style = sizedStyle(placement.width, placement.height);
  style.positionType = PositionType::absolute;
  style.inset.left = Length{.unit = LengthUnit::points, .value = placement.x};
  style.inset.top = Length{.unit = LengthUnit::points, .value = placement.y};
  const auto node = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.setStyle(node, style).has_value());
  REQUIRE(scene.appendChild(placement.parent, node).has_value());
  return node;
}

bool isRect(const Frame& rect, const Frame& expected)
{
  return rect.x == expected.x && rect.y == expected.y &&
         rect.width == expected.width && rect.height == expected.height;
}

NodeInfo infoOf(const Scene& scene, NodeHandle node)
{
  auto info = scene.info(node);
  REQUIRE(info.has_value());
  return *info;
}

std::span<const Frame> update(Scene& scene)
{
  auto updated = scene.update(VIEWPORT);
  REQUIRE(updated.has_value());
  return *updated;
}

NodeHandle hitAt(const Scene& scene, const nacar::scene::Point& point)
{
  const auto hit = scene.hitTest(point);
  REQUIRE(hit.has_value());
  return hit.value_or(NodeHandle{});
}

bool covers(std::span<const Frame> damage, const nacar::scene::Point& point)
{
  for (const auto& rect : damage) {
    if (point.x >= rect.x && point.x < rect.x + rect.width &&
        point.y >= rect.y && point.y < rect.y + rect.height) {
      return true;
    }
  }
  return false;
}
}

TEST_CASE("sibling frames follow the child order and style changes",
          "[scene][layout]")
{
  auto scene = makeScene();
  const auto first =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  const auto second =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 20.0F});
  const auto third =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 30.0F});
  update(scene);
  CHECK(infoOf(scene, first).frame.y == 0.0F);
  CHECK(infoOf(scene, second).frame.y == 10.0F);
  CHECK(infoOf(scene, third).frame.y == 30.0F);
  CHECK(infoOf(scene, third).bounds.y == 30.0F);

  auto taller = Style{};
  taller.height = Length{.unit = LengthUnit::points, .value = 40.0F};
  REQUIRE(scene.setStyle(second, taller).has_value());
  update(scene);
  CHECK(infoOf(scene, third).frame.y == 50.0F);
  CHECK(infoOf(scene, third).bounds.y == 50.0F);
}

TEST_CASE("a moved ancestor moves the absolute bounds of its descendants",
          "[scene][layout]")
{
  auto scene = makeScene();
  const auto parent =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 50.0F, .height = 10.0F});
  const auto child =
      makeSized(scene, Sized{.parent = parent, .width = 10.0F, .height = 5.0F});
  update(scene);
  CHECK(infoOf(scene, child).bounds.y == 0.0F);

  const auto before = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.setStyle(before, sizedStyle(10.0F, 7.0F)).has_value());
  REQUIRE(scene.insertBefore(parent, before).has_value());
  update(scene);
  CHECK(infoOf(scene, parent).bounds.y == 7.0F);
  CHECK(infoOf(scene, child).bounds.y == 7.0F);
}

TEST_CASE("reparenting a subtree keeps its styles and its children's order",
          "[scene][layout]")
{
  auto scene = makeScene();
  const auto first =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 50.0F, .height = 20.0F});
  const auto second =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 50.0F, .height = 20.0F});
  const auto keep =
      makeSized(scene, Sized{.parent = first, .width = 10.0F, .height = 5.0F});
  const auto moved =
      makeSized(scene, Sized{.parent = first, .width = 10.0F, .height = 6.0F});
  const auto host =
      makeSized(scene, Sized{.parent = second, .width = 10.0F, .height = 4.0F});
  update(scene);
  CHECK(infoOf(scene, moved).frame.y == 5.0F);

  REQUIRE(scene.reparent(moved, host).has_value());
  update(scene);
  CHECK(infoOf(scene, keep).frame.y == 0.0F);
  CHECK(infoOf(scene, host).frame.y == 0.0F);
  CHECK(infoOf(scene, moved).frame.height == 6.0F);
  CHECK(infoOf(scene, moved).frame.y == 0.0F);
  CHECK(infoOf(scene, moved).bounds.y == 20.0F);
  CHECK(scene.layoutNodeCount() == scene.nodeCount());
}

TEST_CASE("an update with nothing dirty does no layout and reports no damage",
          "[scene][counters]")
{
  auto scene = makeScene();
  makeSized(scene,
            Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  update(scene);
  const auto before = scene.counters();

  const auto damage = update(scene);
  CHECK(damage.empty());
  CHECK(scene.counters().layoutPasses == before.layoutPasses);
  CHECK(scene.counters().nodesVisited == before.nodesVisited);
}

TEST_CASE("a paint change visits only the changed node and damages its area",
          "[scene][counters][damage]")
{
  auto scene = makeScene();
  const auto rect =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  makeSized(scene,
            Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  update(scene);
  const auto before = scene.counters();

  REQUIRE(scene.setFill(rect, Color{.red = 255}).has_value());
  const auto damage = update(scene);
  CHECK(scene.counters().layoutPasses == before.layoutPasses);
  CHECK(scene.counters().nodesVisited == before.nodesVisited + 1);
  REQUIRE(damage.size() == 1);
  CHECK(isRect(damage[0],
               Frame{.x = 0.0F, .y = 0.0F, .width = 10.0F, .height = 10.0F}));

  REQUIRE(scene.setVisible(rect, false).has_value());
  const auto hidden = update(scene);
  REQUIRE(hidden.size() == 1);
  CHECK(isRect(hidden[0],
               Frame{.x = 0.0F, .y = 0.0F, .width = 10.0F, .height = 10.0F}));
}

TEST_CASE("a moved node damages both its old and its new bounds",
          "[scene][damage]")
{
  auto scene = makeScene();
  const auto first =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  const auto second =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  update(scene);

  REQUIRE(scene.reparent(first, scene.root()).has_value());
  const auto damage = update(scene);
  CHECK(infoOf(scene, second).bounds.y == 0.0F);
  CHECK(infoOf(scene, first).bounds.y == 10.0F);
  CHECK(covers(damage, nacar::scene::Point{.x = 5.0F, .y = 5.0F}));
  CHECK(covers(damage, nacar::scene::Point{.x = 5.0F, .y = 15.0F}));
}

TEST_CASE("a clipping ancestor limits the damage of its children",
          "[scene][damage]")
{
  auto scene = makeScene();
  const auto clip =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  REQUIRE(scene.setClipsChildren(clip, true).has_value());
  const auto child =
      makeSized(scene, Sized{.parent = clip, .width = 50.0F, .height = 50.0F});
  update(scene);

  REQUIRE(scene.setFill(child, Color{.red = 1}).has_value());
  const auto damage = update(scene);
  REQUIRE(damage.size() == 1);
  CHECK(isRect(damage[0],
               Frame{.x = 0.0F, .y = 0.0F, .width = 10.0F, .height = 10.0F}));
}

TEST_CASE(
    "a rounded child that moves inside a fully covered clip damages the clip",
    "[scene][damage]")
{
  auto scene = makeScene();
  const auto clip =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  REQUIRE(scene.setClipsChildren(clip, true).has_value());
  const auto child =
      makeSized(scene, Sized{.parent = clip, .width = 50.0F, .height = 50.0F});
  REQUIRE(scene.setFill(child, Color{.red = 1}).has_value());
  REQUIRE(scene.setCorners(child, Corners{.topLeft = 6.0F}).has_value());
  update(scene);

  auto style = sizedStyle(50.0F, 50.0F);
  style.positionType = PositionType::absolute;
  style.inset.left = Length{.unit = LengthUnit::points, .value = -3.0F};
  style.inset.top = Length{.unit = LengthUnit::points, .value = -3.0F};
  REQUIRE(scene.setStyle(child, style).has_value());
  const auto damage = update(scene);
  CHECK(infoOf(scene, child).bounds.x == -3.0F);
  CHECK(covers(damage, nacar::scene::Point{.x = 1.0F, .y = 1.0F}));
}

TEST_CASE("invalid viewports are rejected and the scene keeps working",
          "[scene][update][errors]")
{
  auto scene = makeScene();
  const auto infinite = std::numeric_limits<float>::infinity();
  const auto nan = std::numeric_limits<float>::quiet_NaN();
  for (const auto& viewport : {Viewport{.width = nan, .height = 1.0F},
                               Viewport{.width = 1.0F, .height = -1.0F},
                               Viewport{.width = infinite, .height = 1.0F}}) {
    const auto result = scene.update(viewport);
    REQUIRE(!result.has_value());
    CHECK(nacar::is(result.error(), nacar::scene_errors::INVALID_VIEWPORT));
  }
  CHECK(scene.update(VIEWPORT).has_value());
}

TEST_CASE("component rows exist only for the nodes that set them",
          "[scene][components]")
{
  auto scene = makeScene();
  const auto rect =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  const auto text = makeNode(scene, NodeKind::text);
  CHECK(scene.componentRows().fills == 0);

  REQUIRE(scene.setFill(rect, Color{.red = 1, .alpha = 255}).has_value());
  REQUIRE(scene.setBorder(rect, Border{.width = 2.0F}).has_value());
  REQUIRE(scene.setCorners(rect, Corners{.topLeft = 3.0F}).has_value());
  REQUIRE(scene.setOpacity(rect, 0.5F).has_value());
  REQUIRE(scene.setResource(text, 7U).has_value());
  const auto rows = scene.componentRows();
  CHECK(rows.fills == 1);
  CHECK(rows.borders == 1);
  CHECK(rows.corners == 1);
  CHECK(rows.opacities == 1);
  CHECK(rows.resources == 1);

  const auto info = infoOf(scene, rect);
  REQUIRE(info.fill.has_value());
  CHECK(info.fill.value_or(Color{}).red == 1);
  CHECK(info.opacity == 0.5F);
  CHECK(info.border.value_or(Border{}).width == 2.0F);
  CHECK(info.corners.value_or(Corners{}).topLeft == 3.0F);
  CHECK(!info.resource.has_value());
  CHECK(infoOf(scene, text).resource == 7U);

  REQUIRE(scene.removeSubtree(rect).has_value());
  CHECK(scene.componentRows().fills == 0);
  CHECK(scene.componentRows().opacities == 0);
  CHECK(scene.componentRows().borders == 0);
  CHECK(scene.componentRows().corners == 0);
  CHECK(scene.componentRows().resources == 1);
}

TEST_CASE("paint values are validated against their ranges and kinds",
          "[scene][components][errors]")
{
  auto scene = makeScene();
  const auto rect =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  const auto group = makeNode(scene, NodeKind::group);
  const auto image = makeNode(scene, NodeKind::image);
  const auto nan = std::numeric_limits<float>::quiet_NaN();

  auto result = scene.setOpacity(rect, nan);
  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::scene_errors::INVALID_VALUE));
  result = scene.setOpacity(rect, 1.5F);
  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::scene_errors::INVALID_VALUE));
  result = scene.setBorder(rect, Border{.width = -1.0F});
  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::scene_errors::INVALID_VALUE));
  result = scene.setCorners(rect, Corners{.bottomLeft = -1.0F});
  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::scene_errors::INVALID_VALUE));
  result = scene.setResource(group, 1U);
  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::scene_errors::WRONG_KIND));
  CHECK(scene.setResource(image, 1U).has_value());
}

TEST_CASE("info reports the links, the flags and the parent", "[scene][info]")
{
  auto scene = makeScene();
  const auto first =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  const auto second =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  const auto root = infoOf(scene, scene.root());
  CHECK(root.firstChild == first);
  CHECK(root.lastChild == second);
  CHECK(root.childCount == 2);
  CHECK(infoOf(scene, first).nextSibling == second);
  CHECK(infoOf(scene, second).previousSibling == first);
  CHECK(infoOf(scene, second).parent == scene.root());
  CHECK(infoOf(scene, first).visible);
  CHECK(infoOf(scene, first).hitTestable);
  CHECK(!infoOf(scene, first).clipsChildren);

  REQUIRE(scene.setVisible(first, false).has_value());
  REQUIRE(scene.setHitTestable(first, false).has_value());
  REQUIRE(scene.setClipsChildren(first, true).has_value());
  CHECK(!infoOf(scene, first).visible);
  CHECK(!infoOf(scene, first).hitTestable);
  CHECK(infoOf(scene, first).clipsChildren);
}

TEST_CASE("the hot record fits the node budget and the footprint is printed",
          "[scene][budget]")
{
  const auto footprint = Scene::footprint();
  CHECK(footprint.hotBytesPerNode <= nacar::scene::NODE_BYTE_BUDGET);
  WARN("hot bytes per node " << footprint.hotBytesPerNode << " of "
                             << nacar::scene::NODE_BYTE_BUDGET);
  WARN("cold row bytes: fill "
       << footprint.fillRowBytes << ", border " << footprint.borderRowBytes
       << ", corners " << footprint.cornersRowBytes << ", opacity "
       << footprint.opacityRowBytes << ", resource "
       << footprint.resourceRowBytes << "; sparse index per slot "
       << footprint.sparseIndexBytesPerSlot);
}

TEST_CASE("reparenting a node above an overlapping sibling damages its painted "
          "area once",
          "[scene][damage]")
{
  auto scene = makeScene();
  const auto back = placed(scene, Placement{.parent = scene.root(),
                                            .x = 10.0F,
                                            .y = 10.0F,
                                            .width = 20.0F,
                                            .height = 20.0F});
  placed(scene, Placement{.parent = scene.root(),
                          .x = 15.0F,
                          .y = 15.0F,
                          .width = 20.0F,
                          .height = 20.0F});
  update(scene);

  REQUIRE(scene.reparent(back, scene.root()).has_value());
  const auto damage = update(scene);

  REQUIRE(damage.size() == 1U);
  CHECK(isRect(damage[0],
               Frame{.x = 10.0F, .y = 10.0F, .width = 20.0F, .height = 20.0F}));
  CHECK(covers(damage, nacar::scene::Point{.x = 16.0F, .y = 16.0F}));
}

TEST_CASE("changing the opacity of a node damages the areas of its "
          "descendants",
          "[scene][damage]")
{
  auto scene = makeScene();
  const auto group = placed(scene, Placement{.parent = scene.root(),
                                             .x = 10.0F,
                                             .y = 10.0F,
                                             .width = 20.0F,
                                             .height = 20.0F});
  placed(scene, Placement{.parent = group,
                          .x = 25.0F,
                          .y = 25.0F,
                          .width = 30.0F,
                          .height = 30.0F});
  update(scene);

  REQUIRE(scene.setOpacity(group, 0.5F).has_value());
  const auto damage = update(scene);

  CHECK(covers(damage, nacar::scene::Point{.x = 50.0F, .y = 50.0F}));
}

TEST_CASE("reparenting a node under a detached node damages its old area once",
          "[scene][damage]")
{
  auto scene = makeScene();
  const auto node = placed(scene, Placement{.parent = scene.root(),
                                            .x = 10.0F,
                                            .y = 10.0F,
                                            .width = 20.0F,
                                            .height = 20.0F});
  update(scene);

  const auto detached = makeNode(scene, NodeKind::group);
  REQUIRE(scene.reparent(node, detached).has_value());
  const auto damage = update(scene);

  REQUIRE(damage.size() == 1U);
  CHECK(isRect(damage[0],
               Frame{.x = 10.0F, .y = 10.0F, .width = 20.0F, .height = 20.0F}));
}

TEST_CASE("moving a shown subtree under a detached node damages where it was",
          "[scene][damage]")
{
  auto scene = makeScene();
  const auto node =
      makeSized(scene,
                Sized{.parent = scene.root(), .width = 10.0F, .height = 10.0F});
  update(scene);

  const auto detached = makeNode(scene, NodeKind::group);
  REQUIRE(scene.reparent(node, detached).has_value());
  const auto damage = update(scene);
  CHECK(covers(damage, nacar::scene::Point{.x = 5.0F, .y = 5.0F}));
  CHECK(hitAt(scene, nacar::scene::Point{.x = 5.0F, .y = 5.0F}) ==
        scene.root());
}

namespace
{
Style scatteredAt(std::size_t index, float shift)
{
  auto style = sizedStyle(4.0F, 4.0F);
  style.positionType = PositionType::absolute;
  const auto column = index % 8U;
  const auto row = index / 8U;
  style.inset.left =
      Length{.unit = LengthUnit::points,
             .value = shift + 20.0F * static_cast<float>(column)};
  style.inset.top = Length{.unit = LengthUnit::points,
                           .value = 20.0F * static_cast<float>(row)};
  return style;
}

std::vector<NodeHandle> makeScattered(Scene& scene, std::size_t count)
{
  auto nodes = std::vector<NodeHandle>{};
  for (auto index = std::size_t{0}; index < count; ++index) {
    const auto node = makeNode(scene, NodeKind::rect);
    REQUIRE(scene.setStyle(node, scatteredAt(index, 0.0F)).has_value());
    REQUIRE(scene.appendChild(scene.root(), node).has_value());
    nodes.push_back(node);
  }
  update(scene);
  return nodes;
}

struct ShiftFirstSpec
{
  Scene& scene;
  const std::vector<NodeHandle>& nodes;
  std::size_t count = 0;
};

void shiftFirst(ShiftFirstSpec spec)
{
  const auto [scene, nodes, count] = spec;
  for (auto index = std::size_t{0}; index < count; ++index) {
    REQUIRE(
        scene.setStyle(nodes[index], scatteredAt(index, 10.0F)).has_value());
  }
}
}

TEST_CASE("four moved nodes fill the damage list to exactly the cap",
          "[scene][damage]")
{
  auto scene = makeScene();
  const auto nodes = makeScattered(scene, 40U);
  shiftFirst(ShiftFirstSpec{.scene = scene, .nodes = nodes, .count = 4U});
  const auto damage = update(scene);
  CHECK(damage.size() == nacar::scene::MAX_DAMAGE_RECTS);
  CHECK(covers(damage, nacar::scene::Point{.x = 2.0F, .y = 2.0F}));
  CHECK(covers(damage, nacar::scene::Point{.x = 12.0F, .y = 2.0F}));
}

TEST_CASE("a worst-case update of many scattered nodes keeps the cap",
          "[scene][damage]")
{
  auto scene = makeScene();
  const auto nodes = makeScattered(scene, 40U);
  shiftFirst(
      ShiftFirstSpec{.scene = scene, .nodes = nodes, .count = nodes.size()});
  const auto damage = update(scene);
  CHECK(damage.size() <= nacar::scene::MAX_DAMAGE_RECTS);
  CHECK(damage.size() >= 1U);
  CHECK(covers(damage, nacar::scene::Point{.x = 2.0F, .y = 2.0F}));
  CHECK(covers(damage, nacar::scene::Point{.x = 12.0F, .y = 2.0F}));
  CHECK(covers(damage, nacar::scene::Point{.x = 152.0F, .y = 82.0F}));
}
