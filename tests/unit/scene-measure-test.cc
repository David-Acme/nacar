#include "scene/scene-errors.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-errors.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/measure.hxx>
#include <nacar/layout/style.hxx>
#include <utility>

namespace
{
using nacar::FlexDirection;
using nacar::Length;
using nacar::LengthUnit;
using nacar::MeasureFunction;
using nacar::MeasureRequest;
using nacar::Size;
using nacar::Style;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;

constexpr auto VIEWPORT = Viewport{.width = 200.0F, .height = 100.0F};

struct Sized
{
  float width = 0.0F;
  float height = 0.0F;
  std::size_t calls = 0;
};

Size measureSized(void* context, const MeasureRequest&)
{
  auto* sized = static_cast<Sized*>(context);
  sized->calls += 1;
  return Size{.width = sized->width, .height = sized->height};
}

Size measureNegative(void*, const MeasureRequest&)
{
  return Size{.width = -1.0F, .height = 4.0F};
}

nacar::Length points(float value)
{
  return Length{.unit = LengthUnit::points, .value = value};
}

Scene makeScene()
{
  auto scene = std::move(*Scene::create());
  auto column = Style{};
  column.alignItems = nacar::Align::flexStart;
  REQUIRE(scene.setStyle(scene.root(), column).has_value());
  return scene;
}

struct ChildSpec
{
  Scene& scene;
  NodeHandle parent;
  NodeKind kind{};
};

NodeHandle addChild(const ChildSpec& request)
{
  const auto& [scene, parent, kind] = request;
  auto created = scene.createNode(kind);
  REQUIRE(created.has_value());
  REQUIRE(scene.appendChild(parent, *created).has_value());
  return *created;
}

MeasureFunction measureWith(Sized& sized)
{
  return MeasureFunction{.callback = measureSized, .context = &sized};
}
}

TEST_CASE("only text and image nodes accept a measure function",
          "[scene][measure]")
{
  auto scene = makeScene();
  auto sized = Sized{.width = 10.0F, .height = 5.0F};
  const auto group = addChild(ChildSpec{.scene = scene,
                                        .parent = scene.root(),
                                        .kind = NodeKind::group});
  const auto rect = addChild(ChildSpec{.scene = scene,
                                       .parent = scene.root(),
                                       .kind = NodeKind::rect});
  const auto text = addChild(ChildSpec{.scene = scene,
                                       .parent = scene.root(),
                                       .kind = NodeKind::text});
  const auto image = addChild(ChildSpec{.scene = scene,
                                        .parent = scene.root(),
                                        .kind = NodeKind::image});

  const auto onGroup = scene.setMeasure(group, measureWith(sized));
  REQUIRE_FALSE(onGroup.has_value());
  CHECK(nacar::is(onGroup.error(), nacar::scene_errors::WRONG_KIND));

  const auto onRect = scene.setMeasure(rect, measureWith(sized));
  REQUIRE_FALSE(onRect.has_value());
  CHECK(nacar::is(onRect.error(), nacar::scene_errors::WRONG_KIND));

  CHECK(scene.setMeasure(text, measureWith(sized)).has_value());
  CHECK(scene.setMeasure(image, measureWith(sized)).has_value());
}

TEST_CASE("an empty measure function is rejected", "[scene][measure]")
{
  auto scene = makeScene();
  const auto text = addChild(ChildSpec{.scene = scene,
                                       .parent = scene.root(),
                                       .kind = NodeKind::text});
  const auto result = scene.setMeasure(text, MeasureFunction{});
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::layout_errors::INVALID_MEASURE));
}

TEST_CASE("a measured text node takes the size its measure reports",
          "[scene][measure]")
{
  auto scene = makeScene();
  auto sized = Sized{.width = 30.0F, .height = 12.0F};
  const auto text = addChild(ChildSpec{.scene = scene,
                                       .parent = scene.root(),
                                       .kind = NodeKind::text});
  REQUIRE(scene.setMeasure(text, measureWith(sized)).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto info = scene.info(text);
  REQUIRE(info.has_value());
  CHECK(info->frame.width == 30.0F);
  CHECK(info->frame.height == 12.0F);
  CHECK(sized.calls > 0U);
}

TEST_CASE("a measured image node takes the size its measure reports",
          "[scene][measure]")
{
  auto scene = makeScene();
  auto sized = Sized{.width = 8.0F, .height = 6.0F};
  const auto image = addChild(ChildSpec{.scene = scene,
                                        .parent = scene.root(),
                                        .kind = NodeKind::image});
  REQUIRE(scene.setMeasure(image, measureWith(sized)).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto info = scene.info(image);
  REQUIRE(info.has_value());
  CHECK(info->frame.width == 8.0F);
  CHECK(info->frame.height == 6.0F);
}

TEST_CASE("replacing the measure function re-lays out the node",
          "[scene][measure]")
{
  auto scene = makeScene();
  auto first = Sized{.width = 30.0F, .height = 12.0F};
  auto second = Sized{.width = 50.0F, .height = 20.0F};
  const auto text = addChild(ChildSpec{.scene = scene,
                                       .parent = scene.root(),
                                       .kind = NodeKind::text});
  REQUIRE(scene.setMeasure(text, measureWith(first)).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  REQUIRE(scene.setMeasure(text, measureWith(second)).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto info = scene.info(text);
  REQUIRE(info.has_value());
  CHECK(info->frame.width == 50.0F);
  CHECK(info->frame.height == 20.0F);
}

TEST_CASE("a new resource on a measured node measures it again, and an update "
          "with nothing dirty measures nothing",
          "[scene][measure]")
{
  auto scene = makeScene();
  auto sized = Sized{.width = 30.0F, .height = 12.0F};
  const auto text = addChild(ChildSpec{.scene = scene,
                                       .parent = scene.root(),
                                       .kind = NodeKind::text});
  REQUIRE(scene.setMeasure(text, measureWith(sized)).has_value());
  REQUIRE(scene.setResource(text, 1U).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  sized.width = 44.0F;
  const auto calls = sized.calls;
  REQUIRE(scene.update(VIEWPORT).has_value());
  CHECK(sized.calls == calls);
  CHECK(scene.info(text)->frame.width == 30.0F);

  REQUIRE(scene.setResource(text, 2U).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  CHECK(sized.calls > calls);
  CHECK(scene.info(text)->frame.width == 44.0F);
}

TEST_CASE("a measured text node keeps its width in a row and the flex-grow "
          "sibling takes the rest",
          "[scene][measure][layout]")
{
  auto scene = makeScene();
  auto row = Style{};
  row.flexDirection = FlexDirection::row;
  row.width = points(100.0F);
  row.height = points(20.0F);
  const auto container = addChild(ChildSpec{.scene = scene,
                                            .parent = scene.root(),
                                            .kind = NodeKind::group});
  REQUIRE(scene.setStyle(container, row).has_value());

  auto sized = Sized{.width = 30.0F, .height = 12.0F};
  const auto text = addChild(
      ChildSpec{.scene = scene, .parent = container, .kind = NodeKind::text});
  REQUIRE(scene.setMeasure(text, measureWith(sized)).has_value());
  auto measured = Style{};
  measured.alignSelf = nacar::Align::flexStart;
  REQUIRE(scene.setStyle(text, measured).has_value());

  auto grow = Style{};
  grow.flexGrow = 1.0F;
  grow.height = points(12.0F);
  const auto sibling = addChild(
      ChildSpec{.scene = scene, .parent = container, .kind = NodeKind::rect});
  REQUIRE(scene.setStyle(sibling, grow).has_value());

  REQUIRE(scene.update(VIEWPORT).has_value());
  const auto textInfo = scene.info(text);
  const auto siblingInfo = scene.info(sibling);
  REQUIRE(textInfo.has_value());
  REQUIRE(siblingInfo.has_value());
  CHECK(textInfo->frame.x == 0.0F);
  CHECK(textInfo->frame.width == 30.0F);
  CHECK(textInfo->frame.height == 12.0F);
  CHECK(siblingInfo->frame.x == 30.0F);
  CHECK(siblingInfo->frame.width == 70.0F);
}

TEST_CASE("a measure that reports a negative size fails the update",
          "[scene][measure]")
{
  auto scene = makeScene();
  const auto text = addChild(ChildSpec{.scene = scene,
                                       .parent = scene.root(),
                                       .kind = NodeKind::text});
  REQUIRE(scene.setMeasure(text, MeasureFunction{.callback = measureNegative})
              .has_value());
  const auto updated = scene.update(VIEWPORT);
  REQUIRE_FALSE(updated.has_value());
  CHECK(nacar::is(updated.error(), nacar::layout_errors::INVALID_MEASURE));
}

TEST_CASE("a reparented measured text node keeps its measure",
          "[scene][measure]")
{
  auto scene = makeScene();
  auto box = Style{};
  box.width = points(100.0F);
  box.height = points(40.0F);
  box.alignItems = nacar::Align::flexStart;
  const auto container = addChild(ChildSpec{.scene = scene,
                                            .parent = scene.root(),
                                            .kind = NodeKind::group});
  REQUIRE(scene.setStyle(container, box).has_value());

  auto sized = Sized{.width = 30.0F, .height = 12.0F};
  const auto text = addChild(ChildSpec{.scene = scene,
                                       .parent = scene.root(),
                                       .kind = NodeKind::text});
  REQUIRE(scene.setMeasure(text, measureWith(sized)).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  REQUIRE(scene.reparent(text, container).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto info = scene.info(text);
  REQUIRE(info.has_value());
  CHECK(info->frame.width == 30.0F);
  CHECK(info->frame.height == 12.0F);
}
