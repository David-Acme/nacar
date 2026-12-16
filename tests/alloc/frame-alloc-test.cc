#include "allocation-counter.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "frame/repaint-rects.hxx"
#include "render-canvas.hxx"
#include "render/paint.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <utility>
#include <vector>

namespace
{
namespace support = nacar::render_test;
using nacar::frame::DisplayListBuilder;
using nacar::frame::paintRegions;
using nacar::frame::RegionPaint;
using nacar::frame::RepaintInput;
using nacar::frame::repaintRects;
using nacar::render::PixelRect;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;

constexpr auto NODE_COUNT = std::size_t{2000};
constexpr auto ROUNDS = std::size_t{300};
constexpr auto WIDTH = std::uint32_t{256};
constexpr auto HEIGHT = std::uint32_t{192};
constexpr auto VIEWPORT = Viewport{.width = 256.0F, .height = 192.0F};

nacar::Length points(float value)
{
  return nacar::Length{.unit = nacar::LengthUnit::points, .value = value};
}

nacar::Style boxStyle(nacar::Frame box)
{
  auto style = nacar::Style{};
  style.positionType = nacar::PositionType::absolute;
  style.inset.left = points(box.x);
  style.inset.top = points(box.y);
  style.width = points(box.width);
  style.height = points(box.height);
  return style;
}

std::vector<NodeHandle> buildTree(Scene& scene)
{
  auto handles = std::vector<NodeHandle>{};
  handles.reserve(NODE_COUNT);
  for (auto index = std::size_t{0}; index < NODE_COUNT; ++index) {
    const auto node = scene.createNode(NodeKind::rect);
    REQUIRE(node.has_value());
    const auto column = static_cast<float>(index % 40);
    const auto row = static_cast<float>((index / 40) % 40);
    REQUIRE(scene
                .setStyle(*node, boxStyle(nacar::Frame{.x = column * 6.0F,
                                                       .y = row * 4.0F,
                                                       .width = 8.0F,
                                                       .height = 6.0F}))
                .has_value());
    const auto parent = handles.empty() || index % 5 == 0
                            ? scene.root()
                            : handles[(index * 7) % handles.size()];
    REQUIRE(scene.appendChild(parent, *node).has_value());
    REQUIRE(scene.setFill(*node, Color{.red = 1, .alpha = 255}).has_value());
    handles.push_back(*node);
  }
  return handles;
}
}

TEST_CASE("the allocation counter sees a heap allocation in this binary",
          "[frame][alloc]")
{
  const auto before = nacar::test::allocationCount();

  const auto block = std::make_unique<std::uint64_t>(1U);
  const std::uint64_t* volatile sink = block.get();

  CHECK(nacar::test::allocationCount() - before >= 1U);
  CHECK(sink == block.get());
}

TEST_CASE("steady-state colour changes through the frame pipeline allocate "
          "nothing",
          "[frame][alloc]")
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  auto scene = std::move(*created);
  const auto handles = buildTree(scene);
  auto builder = DisplayListBuilder{};
  auto partial = support::makeCanvas(WIDTH, HEIGHT);
  auto rects = std::vector<PixelRect>{};
  const auto surface = PixelRect{
      .x = 0,
      .y = 0,
      .width = static_cast<std::int32_t>(WIDTH),
      .height = static_cast<std::int32_t>(HEIGHT),
  };
  const auto frame = [&](std::uint8_t red) {
    REQUIRE(scene
                .setFill(handles[(static_cast<std::size_t>(red) * 13U) %
                                 handles.size()],
                         Color{.red = red, .alpha = 255})
                .has_value());
    const auto damage = scene.update(VIEWPORT);
    REQUIRE(damage.has_value());
    repaintRects(RepaintInput{.damage = *damage, .surface = surface}, rects);
    REQUIRE(builder.build(scene, VIEWPORT).has_value());
    REQUIRE(paintRegions(RegionPaint{
                             .list = builder.list(),
                             .target = support::targetOf(partial),
                             .regions = rects,
                         })
                .has_value());
  };

  REQUIRE(scene.update(VIEWPORT).has_value());
  REQUIRE(builder.build(scene, VIEWPORT).has_value());
  REQUIRE(nacar::frame::paintFull(builder.list(), support::targetOf(partial))
              .has_value());
  frame(1);
  frame(2);

  const auto before = nacar::test::allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    frame(static_cast<std::uint8_t>(round % 250));
  }
  const auto allocated = nacar::test::allocationCount() - before;
  WARN("allocations during colour frames: " << allocated << " over " << ROUNDS
                                            << " frames");
  CHECK(builder.counters().rects > 0U);
  CHECK(allocated == 0U);
}
