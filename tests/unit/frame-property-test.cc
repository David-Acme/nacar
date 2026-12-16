#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "frame/repaint-rects.hxx"
#include "property.hxx"
#include "render-canvas.hxx"
#include "render/paint.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
namespace support = nacar::render_test;
using nacar::frame::DisplayListBuilder;
using nacar::frame::paintFull;
using nacar::frame::paintRegions;
using nacar::frame::RegionPaint;
using nacar::frame::RepaintInput;
using nacar::frame::repaintRects;
using nacar::render::PixelRect;
using nacar::scene::Border;
using nacar::scene::Color;
using nacar::scene::Corners;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using Random = nacar::test::SeededRandom;

constexpr auto PROPERTY_SEED = std::uint64_t{20261216};
constexpr auto WIDTH = std::uint32_t{64};
constexpr auto HEIGHT = std::uint32_t{48};
constexpr auto VIEWPORT = Viewport{.width = 64.0F, .height = 48.0F};
constexpr auto STEPS_PER_CASE = std::size_t{12};
constexpr auto MAX_OPERATIONS_PER_STEP = std::uint64_t{5};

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

struct Range
{
  std::int64_t low = 0;
  std::int64_t high = 0;
};

float halfUnits(Random& random, Range range)
{
  return static_cast<float>(random.between(range.low, range.high)) * 0.5F;
}

nacar::Frame randomBox(Random& random)
{
  return nacar::Frame{
      .x = halfUnits(random, Range{.low = -20, .high = 130}),
      .y = halfUnits(random, Range{.low = -20, .high = 100}),
      .width = halfUnits(random, Range{.low = 0, .high = 80}),
      .height = halfUnits(random, Range{.low = 0, .high = 60}),
  };
}

Color randomColour(Random& random)
{
  return Color{
      .red = static_cast<std::uint8_t>(random.below(256)),
      .green = static_cast<std::uint8_t>(random.below(256)),
      .blue = static_cast<std::uint8_t>(random.below(256)),
      .alpha = static_cast<std::uint8_t>(random.below(256)),
  };
}

NodeHandle randomNode(Random& random, const std::vector<NodeHandle>& nodes)
{
  return nodes[random.below(nodes.size())];
}

struct Playground
{
  Scene& scene;
  Random& random;
  std::vector<NodeHandle>& nodes;
};

void mutate(Playground playground)
{
  auto& scene = playground.scene;
  auto& random = playground.random;
  auto& nodes = playground.nodes;
  const auto kinds = std::vector<NodeKind>{NodeKind::group, NodeKind::rect,
                                           NodeKind::text, NodeKind::image};
  const auto opacities = std::vector<float>{0.0F, 0.25F, 0.5F, 0.75F, 1.0F};
  const auto borderWidths = std::vector<float>{0.0F, 1.0F, 2.5F, 4.0F};
  const auto radii = std::vector<float>{0.0F, 3.0F, 9.0F};
  const auto operation = random.below(10);
  const auto target = randomNode(random, nodes);
  switch (operation) {
    case 0: {
      const auto kind = kinds[random.below(kinds.size())];
      const auto created = scene.createNode(kind);
      if (!created.has_value()) {
        return;
      }
      static_cast<void>(scene.setStyle(*created, boxStyle(randomBox(random))));
      static_cast<void>(scene.appendChild(target, *created));
      nodes.push_back(*created);
      return;
    }
    case 1:
      static_cast<void>(scene.setFill(target, randomColour(random)));
      return;
    case 2:
      static_cast<void>(
          scene.setOpacity(target, opacities[random.below(opacities.size())]));
      return;
    case 3:
      static_cast<void>(
          scene.setBorder(target, Border{.width = borderWidths[random.below(
                                             borderWidths.size())],
                                         .colour = randomColour(random)}));
      return;
    case 4: {
      const auto radius = radii[random.below(radii.size())];
      static_cast<void>(
          scene.setCorners(target, Corners{.topLeft = radius,
                                           .topRight = radius,
                                           .bottomRight = radius,
                                           .bottomLeft = radius}));
      return;
    }
    case 5:
      static_cast<void>(scene.setVisible(target, random.below(4) != 0));
      return;
    case 6:
      static_cast<void>(scene.setClipsChildren(target, random.below(2) != 0));
      return;
    case 7:
      static_cast<void>(scene.setStyle(target, boxStyle(randomBox(random))));
      return;
    case 9:
      static_cast<void>(scene.reparent(target, randomNode(random, nodes)));
      return;
    default:
      if (target != scene.root()) {
        static_cast<void>(scene.removeSubtree(target));
      }
      return;
  }
}

std::optional<std::string> runCase(std::uint64_t caseSeed)
{
  auto random = Random{caseSeed};
  auto created = Scene::create();
  if (!created.has_value()) {
    return "scene creation failed";
  }
  auto scene = std::move(*created);
  auto nodes = std::vector<NodeHandle>{scene.root()};
  auto builder = DisplayListBuilder{};
  auto partial = support::makeCanvas(WIDTH, HEIGHT);
  auto full = support::makeCanvas(WIDTH, HEIGHT);
  auto rects = std::vector<PixelRect>{};
  const auto surface = PixelRect{
      .x = 0,
      .y = 0,
      .width = static_cast<std::int32_t>(WIDTH),
      .height = static_cast<std::int32_t>(HEIGHT),
  };

  if (!scene.update(VIEWPORT).has_value() ||
      !builder.build(scene, VIEWPORT).has_value() ||
      !paintFull(builder.list(), support::targetOf(partial)).has_value()) {
    return "the first frame failed";
  }

  for (auto step = std::size_t{0}; step < STEPS_PER_CASE; ++step) {
    const auto operations = 1U + random.below(MAX_OPERATIONS_PER_STEP);
    for (auto operation = std::uint64_t{0}; operation < operations;
         ++operation) {
      mutate(Playground{.scene = scene, .random = random, .nodes = nodes});
    }
    const auto damage = scene.update(VIEWPORT);
    if (!damage.has_value()) {
      return "update failed at step " + std::to_string(step);
    }
    repaintRects(RepaintInput{.damage = *damage, .surface = surface}, rects);
    if (!builder.build(scene, VIEWPORT).has_value()) {
      return "build failed at step " + std::to_string(step);
    }
    const auto regional = paintRegions(RegionPaint{
        .list = builder.list(),
        .target = support::targetOf(partial),
        .regions = rects,
    });
    if (!regional.has_value()) {
      return "partial paint failed at step " + std::to_string(step);
    }
    if (!paintFull(builder.list(), support::targetOf(full)).has_value()) {
      return "full paint failed at step " + std::to_string(step);
    }
    if (partial.pixels != full.pixels) {
      return "partial repaint differs from full repaint at step " +
             std::to_string(step);
    }
  }
  return std::nullopt;
}
}

TEST_CASE("random scenes and random mutations: a partial repaint equals the "
          "full repaint byte for byte",
          "[frame][property]")
{
  nacar::test_support::checkProperty(nacar::test_support::PropertySpec{
      .name = "frame partial repaint",
      .seed = PROPERTY_SEED,
      .generate = [](Random& random) { return random.next(); },
      .check =
          [](std::uint64_t caseSeed) {
            auto failure = runCase(caseSeed);
            if (failure.has_value()) {
              *failure += " (case seed " + std::to_string(caseSeed) + ")";
            }
            return failure;
          }});
}
