#include "display-list-bytes.hxx"
#include "frame/display-list-builder.hxx"
#include "render/display-list.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <utility>
#include <vector>

namespace
{
using nacar::frame::DisplayListBuilder;
using nacar::render_test::serialize;
using nacar::render_test::serializeCounters;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;

constexpr auto VIEWPORT = Viewport{.width = 100.0F, .height = 80.0F};
constexpr auto WIDE = Viewport{.width = 120.0F, .height = 90.0F};
constexpr auto WIDER = Viewport{.width = 120.0F, .height = 80.0F};
constexpr auto TALLER = Viewport{.width = 100.0F, .height = 90.0F};

struct Twins
{
  Scene incremental;
  Scene reference;
  DisplayListBuilder builder;
};

struct RectSpec
{
  NodeHandle parent{};
  nacar::Frame box{};
  Color fill{};
};

Scene makeScene()
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  return std::move(*created);
}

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

NodeHandle createRect(Scene& scene, const RectSpec& spec)
{
  auto created = scene.createNode(NodeKind::rect);
  REQUIRE(created.has_value());
  REQUIRE(scene.setStyle(*created, boxStyle(spec.box)).has_value());
  REQUIRE(scene.setFill(*created, spec.fill).has_value());
  REQUIRE(scene.appendChild(spec.parent, *created).has_value());
  return *created;
}

NodeHandle makeRect(Twins& twins, const RectSpec& spec)
{
  const auto first = createRect(twins.incremental, spec);
  static_cast<void>(createRect(twins.reference, spec));
  return first;
}

struct FillBothSpec
{
  Twins& twins;
  NodeHandle node;
  Color fill;
};

void fillBoth(FillBothSpec spec)
{
  const auto [twins, node, fill] = spec;
  REQUIRE(twins.incremental.setFill(node, fill).has_value());
  REQUIRE(twins.reference.setFill(node, fill).has_value());
}

DisplayListBuilder coldOf(Twins& twins, const Viewport& viewport)
{
  REQUIRE(twins.reference.update(viewport).has_value());
  auto fresh = DisplayListBuilder{};
  REQUIRE(fresh.build(twins.reference, viewport).has_value());
  return fresh;
}

void checkExact(Twins& twins, const Viewport& viewport)
{
  REQUIRE(twins.incremental.update(viewport).has_value());
  REQUIRE(twins.builder.build(twins.incremental, viewport).has_value());
  const auto fresh = coldOf(twins, viewport);
  CHECK(serialize(twins.builder.list()) == serialize(fresh.list()));
  CHECK(serializeCounters(twins.builder.counters()) ==
        serializeCounters(fresh.counters()));
}
}

TEST_CASE("a colour change matches a full rebuild and keeps the record count",
          "[frame][incremental]")
{
  auto twins = Twins{.incremental = makeScene(),
                     .reference = makeScene(),
                     .builder = DisplayListBuilder{}};
  const auto root = twins.incremental.root();
  static_cast<void>(makeRect(twins, RectSpec{.parent = root,
                                             .box = {.x = 0.0F,
                                                     .y = 0.0F,
                                                     .width = 10.0F,
                                                     .height = 10.0F},
                                             .fill = Color{.red = 1}}));
  const auto middle = makeRect(twins, RectSpec{.parent = root,
                                               .box = {.x = 20.0F,
                                                       .y = 0.0F,
                                                       .width = 10.0F,
                                                       .height = 10.0F},
                                               .fill = Color{.green = 1}});
  static_cast<void>(makeRect(twins, RectSpec{.parent = root,
                                             .box = {.x = 40.0F,
                                                     .y = 0.0F,
                                                     .width = 10.0F,
                                                     .height = 10.0F},
                                             .fill = Color{.blue = 1}}));
  checkExact(twins, VIEWPORT);
  REQUIRE(twins.builder.list().rects.size() == 3);

  fillBoth(FillBothSpec{.twins = twins,
                        .node = middle,
                        .fill = Color{.red = 1, .green = 1}});
  checkExact(twins, VIEWPORT);
  CHECK(twins.builder.list().rects.size() == 3);
}

TEST_CASE("adding, reparenting and removing nodes matches a full rebuild",
          "[frame][incremental]")
{
  auto twins = Twins{.incremental = makeScene(),
                     .reference = makeScene(),
                     .builder = DisplayListBuilder{}};
  const auto root = twins.incremental.root();
  const auto outer = makeRect(twins, RectSpec{.parent = root,
                                              .box = {.x = 0.0F,
                                                      .y = 0.0F,
                                                      .width = 40.0F,
                                                      .height = 40.0F},
                                              .fill = Color{.red = 1}});
  checkExact(twins, VIEWPORT);

  const auto inner = makeRect(twins, RectSpec{.parent = outer,
                                              .box = {.x = 5.0F,
                                                      .y = 5.0F,
                                                      .width = 10.0F,
                                                      .height = 10.0F},
                                              .fill = Color{.green = 1}});
  checkExact(twins, VIEWPORT);

  REQUIRE(twins.incremental.reparent(inner, root).has_value());
  REQUIRE(twins.reference.reparent(inner, root).has_value());
  checkExact(twins, VIEWPORT);

  REQUIRE(twins.incremental.removeSubtree(outer).has_value());
  REQUIRE(twins.reference.removeSubtree(outer).has_value());
  checkExact(twins, VIEWPORT);
  CHECK(twins.builder.list().rects.size() == 1);
}

TEST_CASE("a viewport change rebuilds exactly for the new viewport",
          "[frame][incremental]")
{
  auto twins = Twins{.incremental = makeScene(),
                     .reference = makeScene(),
                     .builder = DisplayListBuilder{}};
  static_cast<void>(makeRect(twins, RectSpec{.parent = twins.incremental.root(),
                                             .box = {.x = 90.0F,
                                                     .y = 70.0F,
                                                     .width = 20.0F,
                                                     .height = 20.0F},
                                             .fill = Color{.blue = 1}}));
  checkExact(twins, VIEWPORT);
  checkExact(twins, WIDE);
  checkExact(twins, VIEWPORT);
}

TEST_CASE("a clipping parent that shrinks in place narrows the clip of "
          "children whose own bounds stay the same",
          "[frame][incremental]")
{
  auto twins = Twins{.incremental = makeScene(),
                     .reference = makeScene(),
                     .builder = DisplayListBuilder{}};
  const auto root = twins.incremental.root();
  const auto clipper = makeRect(twins, RectSpec{.parent = root,
                                                .box = {.x = 0.0F,
                                                        .y = 0.0F,
                                                        .width = 60.0F,
                                                        .height = 40.0F},
                                                .fill = Color{.red = 1}});
  REQUIRE(twins.incremental.setClipsChildren(clipper, true).has_value());
  REQUIRE(twins.reference.setClipsChildren(clipper, true).has_value());
  static_cast<void>(makeRect(twins, RectSpec{.parent = clipper,
                                             .box = {.x = 10.0F,
                                                     .y = 10.0F,
                                                     .width = 70.0F,
                                                     .height = 10.0F},
                                             .fill = Color{.green = 1}}));
  for (auto filler = 0; filler < 4; ++filler) {
    static_cast<void>(
        makeRect(twins, RectSpec{.parent = root,
                                 .box = {.x = 5.0F * static_cast<float>(filler),
                                         .y = 60.0F,
                                         .width = 4.0F,
                                         .height = 4.0F},
                                 .fill = Color{.blue = 1}}));
  }
  checkExact(twins, VIEWPORT);

  const auto narrower = boxStyle(
      nacar::Frame{.x = 0.0F, .y = 0.0F, .width = 30.0F, .height = 40.0F});
  REQUIRE(twins.incremental.setStyle(clipper, narrower).has_value());
  REQUIRE(twins.reference.setStyle(clipper, narrower).has_value());
  checkExact(twins, VIEWPORT);
}

TEST_CASE("a change of only the viewport width or only its height rebuilds "
          "exactly, even when the change journal is short",
          "[frame][incremental]")
{
  auto twins = Twins{.incremental = makeScene(),
                     .reference = makeScene(),
                     .builder = DisplayListBuilder{}};
  const auto root = twins.incremental.root();
  static_cast<void>(makeRect(twins, RectSpec{.parent = root,
                                             .box = {.x = 105.0F,
                                                     .y = 10.0F,
                                                     .width = 10.0F,
                                                     .height = 10.0F},
                                             .fill = Color{.red = 1}}));
  static_cast<void>(makeRect(twins, RectSpec{.parent = root,
                                             .box = {.x = 10.0F,
                                                     .y = 82.0F,
                                                     .width = 10.0F,
                                                     .height = 6.0F},
                                             .fill = Color{.green = 1}}));
  static_cast<void>(makeRect(twins, RectSpec{.parent = root,
                                             .box = {.x = 10.0F,
                                                     .y = 10.0F,
                                                     .width = 10.0F,
                                                     .height = 10.0F},
                                             .fill = Color{.blue = 1}}));
  checkExact(twins, VIEWPORT);
  REQUIRE(twins.builder.list().rects.size() == 1);
  checkExact(twins, WIDER);
  CHECK(twins.builder.list().rects.size() == 2);
  checkExact(twins, VIEWPORT);
  CHECK(twins.builder.list().rects.size() == 1);
  checkExact(twins, TALLER);
  CHECK(twins.builder.list().rects.size() == 2);
  checkExact(twins, VIEWPORT);
  CHECK(twins.builder.list().rects.size() == 1);
}

TEST_CASE("a second builder on the same scene forces the first to rebuild "
          "exactly",
          "[frame][incremental]")
{
  auto twins = Twins{.incremental = makeScene(),
                     .reference = makeScene(),
                     .builder = DisplayListBuilder{}};
  const auto node = makeRect(twins, RectSpec{.parent = twins.incremental.root(),
                                             .box = {.x = 0.0F,
                                                     .y = 0.0F,
                                                     .width = 10.0F,
                                                     .height = 10.0F},
                                             .fill = Color{.red = 1}});
  checkExact(twins, VIEWPORT);

  fillBoth(
      FillBothSpec{.twins = twins, .node = node, .fill = Color{.green = 1}});
  REQUIRE(twins.incremental.update(VIEWPORT).has_value());
  auto other = DisplayListBuilder{};
  REQUIRE(other.build(twins.incremental, VIEWPORT).has_value());
  CHECK(serialize(other.list()) == serialize(coldOf(twins, VIEWPORT).list()));

  fillBoth(
      FillBothSpec{.twins = twins, .node = node, .fill = Color{.blue = 1}});
  checkExact(twins, VIEWPORT);
}

TEST_CASE("a builder reused on another scene rebuilds from that scene",
          "[frame][incremental]")
{
  auto twins = Twins{.incremental = makeScene(),
                     .reference = makeScene(),
                     .builder = DisplayListBuilder{}};
  static_cast<void>(makeRect(twins, RectSpec{.parent = twins.incremental.root(),
                                             .box = {.x = 0.0F,
                                                     .y = 0.0F,
                                                     .width = 10.0F,
                                                     .height = 10.0F},
                                             .fill = Color{.red = 1}}));
  checkExact(twins, VIEWPORT);

  auto alternate = makeScene();
  static_cast<void>(createRect(alternate, RectSpec{.parent = alternate.root(),
                                                   .box = {.x = 3.0F,
                                                           .y = 3.0F,
                                                           .width = 30.0F,
                                                           .height = 30.0F},
                                                   .fill = Color{.green = 1}}));
  REQUIRE(alternate.update(VIEWPORT).has_value());
  REQUIRE(twins.builder.build(alternate, VIEWPORT).has_value());
  auto fresh = DisplayListBuilder{};
  REQUIRE(fresh.build(alternate, VIEWPORT).has_value());
  CHECK(serialize(twins.builder.list()) == serialize(fresh.list()));
}

TEST_CASE(
    "a journal that changes every node falls back to a full rebuild exactly",
    "[frame][incremental]")
{
  auto twins = Twins{.incremental = makeScene(),
                     .reference = makeScene(),
                     .builder = DisplayListBuilder{}};
  const auto root = twins.incremental.root();
  std::vector<NodeHandle> nodes{};
  nodes.reserve(4);
  for (auto index = 0; index < 4; ++index) {
    nodes.push_back(
        makeRect(twins, RectSpec{.parent = root,
                                 .box = {.x = static_cast<float>(index) * 12.0F,
                                         .y = 0.0F,
                                         .width = 10.0F,
                                         .height = 10.0F},
                                 .fill = Color{.red = 1}}));
  }
  checkExact(twins, VIEWPORT);

  for (const auto node : nodes) {
    fillBoth(
        FillBothSpec{.twins = twins, .node = node, .fill = Color{.green = 1}});
  }
  checkExact(twins, VIEWPORT);
  CHECK(twins.builder.list().rects.size() == 4);
}
