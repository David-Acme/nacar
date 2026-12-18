#include "display-list-bytes.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "frame/repaint-rects.hxx"
#include "property.hxx"
#include "render-canvas.hxx"
#include "render/paint.hxx"
#include "scene/scene.hxx"

#include <array>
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
using nacar::render_test::serialize;
using nacar::render_test::serializeCounters;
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
constexpr auto SMALL_VIEWPORT = Viewport{.width = 40.0F, .height = 30.0F};
constexpr auto STEPS_PER_CASE = std::size_t{12};
constexpr auto MAX_BATCH = std::size_t{5};
constexpr auto VIEWPORT_SWITCH_ODDS = std::size_t{12};
constexpr auto FOREIGN_BUILD_ODDS = std::size_t{20};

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

enum class Operation : std::uint8_t
{
  create,
  insertBefore,
  fill,
  opacity,
  border,
  corners,
  visible,
  clipsChildren,
  resize,
  move,
  reorder,
  remove,
  idle,
  foreignBuild,
};

constexpr auto OPERATIONS = std::array<Operation, 14>{
    Operation::create,  Operation::insertBefore,  Operation::fill,
    Operation::opacity, Operation::border,        Operation::corners,
    Operation::visible, Operation::clipsChildren, Operation::resize,
    Operation::move,    Operation::reorder,       Operation::remove,
    Operation::idle,    Operation::foreignBuild,
};

constexpr auto NODE_KINDS = std::array<NodeKind, 4>{
    NodeKind::group,
    NodeKind::rect,
    NodeKind::text,
    NodeKind::image,
};

struct Mutation
{
  Operation operation = Operation::idle;
  std::uint64_t target = 0;
  std::uint64_t parent = 0;
  std::uint64_t value = 0;
  nacar::Frame box{};
  Color colour{};
  NodeKind kind = NodeKind::rect;
};

Mutation drawMutation(Random& random)
{
  return Mutation{
      .operation = OPERATIONS.at(random.below(OPERATIONS.size())),
      .target = random.next(),
      .parent = random.next(),
      .value = random.next(),
      .box = randomBox(random),
      .colour = randomColour(random),
      .kind = NODE_KINDS.at(random.below(NODE_KINDS.size())),
  };
}

struct ApplyMutationSpec
{
  Scene& scene;
  const std::vector<NodeHandle>& nodes;
  const Mutation& mutation;
};

std::optional<NodeHandle> applyMutation(ApplyMutationSpec spec)
{
  const auto [scene, nodes, mutation] = spec;
  const auto target = nodes[mutation.target % nodes.size()];
  const auto parent = nodes[mutation.parent % nodes.size()];
  const auto opacities = std::array<float, 5>{0.0F, 0.25F, 0.5F, 0.75F, 1.0F};
  const auto borderWidths = std::array<float, 4>{0.0F, 1.0F, 2.5F, 4.0F};
  const auto radii = std::array<float, 3>{0.0F, 3.0F, 9.0F};
  switch (mutation.operation) {
    case Operation::create:
    case Operation::insertBefore: {
      const auto created = scene.createNode(mutation.kind);
      if (!created.has_value()) {
        return std::nullopt;
      }
      static_cast<void>(scene.setStyle(*created, boxStyle(mutation.box)));
      const auto placed = mutation.operation == Operation::create
                              ? scene.appendChild(target, *created)
                              : scene.insertBefore(target, *created);
      static_cast<void>(placed);
      return *created;
    }
    case Operation::fill:
      static_cast<void>(scene.setFill(target, mutation.colour));
      break;
    case Operation::opacity:
      static_cast<void>(
          scene.setOpacity(target,
                           opacities.at(mutation.value % opacities.size())));
      break;
    case Operation::border:
      static_cast<void>(
          scene.setBorder(target,
                          Border{.width = borderWidths.at(mutation.value %
                                                          borderWidths.size()),
                                 .colour = mutation.colour}));
      break;
    case Operation::corners: {
      const auto radius = radii.at(mutation.value % radii.size());
      static_cast<void>(
          scene.setCorners(target, Corners{.topLeft = radius,
                                           .topRight = radius,
                                           .bottomRight = radius,
                                           .bottomLeft = radius}));
      break;
    }
    case Operation::visible:
      static_cast<void>(scene.setVisible(target, mutation.value % 4U != 0U));
      break;
    case Operation::clipsChildren:
      static_cast<void>(
          scene.setClipsChildren(target, mutation.value % 2U != 0U));
      break;
    case Operation::resize:
      static_cast<void>(scene.setStyle(target, boxStyle(mutation.box)));
      break;
    case Operation::move:
      static_cast<void>(scene.reparent(target, parent));
      break;
    case Operation::reorder: {
      const auto info = scene.info(target);
      if (info.has_value() && info->parent.has_value()) {
        static_cast<void>(scene.reparent(target, *info->parent));
      }
      break;
    }
    case Operation::remove:
      if (target != scene.root()) {
        static_cast<void>(scene.removeSubtree(target));
      }
      break;
    case Operation::idle:
    case Operation::foreignBuild:
      break;
  }
  return std::nullopt;
}

struct Twin
{
  Scene incremental;
  Scene reference;
  DisplayListBuilder builder;
  DisplayListBuilder foreign;
  std::vector<NodeHandle> nodes;
  support::Canvas partial;
  support::Canvas full;
  std::vector<PixelRect> rects;
  Viewport viewport = VIEWPORT;
};

Scene makeScene()
{
  auto created = Scene::create();
  return std::move(*created);
}

struct CheckFrameSpec
{
  Twin& twin;
  bool viewportChanged = false;
  const std::string& where;
};

std::optional<std::string> checkFrame(CheckFrameSpec spec)
{
  const auto [twin, viewportChanged, where] = spec;
  const auto surface = PixelRect{
      .x = 0,
      .y = 0,
      .width = static_cast<std::int32_t>(WIDTH),
      .height = static_cast<std::int32_t>(HEIGHT),
  };
  const auto damage = twin.incremental.update(twin.viewport);
  if (!damage.has_value()) {
    return "update failed " + where;
  }
  repaintRects(RepaintInput{.damage = *damage, .surface = surface}, twin.rects);
  if (!twin.reference.update(twin.viewport).has_value()) {
    return "reference update failed " + where;
  }
  if (!twin.builder.build(twin.incremental, twin.viewport).has_value()) {
    return "incremental build failed " + where;
  }
  auto fresh = DisplayListBuilder{};
  if (!fresh.build(twin.reference, twin.viewport).has_value()) {
    return "reference build failed " + where;
  }
  if (serialize(twin.builder.list()) != serialize(fresh.list())) {
    return "incremental display list differs from a full rebuild " + where;
  }
  if (serializeCounters(twin.builder.counters()) !=
      serializeCounters(fresh.counters())) {
    return "incremental counters differ from a full rebuild " + where;
  }
  if (!paintFull(fresh.list(), support::targetOf(twin.full)).has_value()) {
    return "reference paint failed " + where;
  }
  if (viewportChanged) {
    if (!paintFull(twin.builder.list(), support::targetOf(twin.partial))
             .has_value()) {
      return "incremental full paint failed " + where;
    }
  }
  else if (!paintRegions(RegionPaint{
                             .list = twin.builder.list(),
                             .target = support::targetOf(twin.partial),
                             .regions = twin.rects,
                         })
                .has_value()) {
    return "incremental partial paint failed " + where;
  }
  if (twin.partial.pixels != twin.full.pixels) {
    return "incremental paint differs from a full rebuild paint " + where;
  }
  return std::nullopt;
}

std::optional<std::string> runCase(std::uint64_t caseSeed, std::size_t maxBatch)
{
  auto random = Random{caseSeed};
  auto twin = Twin{
      .incremental = makeScene(),
      .reference = makeScene(),
      .builder = DisplayListBuilder{},
      .foreign = DisplayListBuilder{},
      .nodes = {},
      .partial = support::makeCanvas(WIDTH, HEIGHT),
      .full = support::makeCanvas(WIDTH, HEIGHT),
      .rects = {},
      .viewport = VIEWPORT,
  };
  twin.nodes.push_back(twin.incremental.root());

  if (auto failure = checkFrame(CheckFrameSpec{.twin = twin,
                                               .viewportChanged = false,
                                               .where = "on the first frame"});
      failure.has_value()) {
    return failure;
  }

  for (auto step = std::size_t{0}; step < STEPS_PER_CASE; ++step) {
    const auto batch = std::size_t{1} + random.below(maxBatch);
    auto viewportChanged = false;
    for (auto position = std::size_t{0}; position < batch; ++position) {
      if (random.below(VIEWPORT_SWITCH_ODDS) == 0U) {
        twin.viewport =
            twin.viewport.width == VIEWPORT.width ? SMALL_VIEWPORT : VIEWPORT;
        viewportChanged = true;
      }
      const auto mutation = drawMutation(random);
      const auto where = "at step " + std::to_string(step) + ", mutation " +
                         std::to_string(position);
      if (mutation.operation == Operation::foreignBuild ||
          random.below(FOREIGN_BUILD_ODDS) == 0U) {
        static_cast<void>(twin.foreign.build(twin.incremental, twin.viewport));
      }
      const auto created =
          applyMutation(ApplyMutationSpec{.scene = twin.incremental,
                                          .nodes = twin.nodes,
                                          .mutation = mutation});
      static_cast<void>(applyMutation(ApplyMutationSpec{.scene = twin.reference,
                                                        .nodes = twin.nodes,
                                                        .mutation = mutation}));
      if (created.has_value()) {
        twin.nodes.push_back(*created);
      }
      const auto last = position + 1U == batch;
      if (last) {
        if (auto failure =
                checkFrame(CheckFrameSpec{.twin = twin,
                                          .viewportChanged = viewportChanged,
                                          .where = where});
            failure.has_value()) {
          return failure;
        }
      }
    }
  }
  return std::nullopt;
}
}

TEST_CASE("random scenes and random mutations: after every mutation the "
          "incremental display list, its counters and its paint equal a full "
          "rebuild",
          "[frame][property]")
{
  nacar::test_support::checkProperty(nacar::test_support::PropertySpec{
      .name = "frame incremental build after every mutation",
      .seed = PROPERTY_SEED,
      .generate = [](Random& random) { return random.next(); },
      .check =
          [](std::uint64_t caseSeed) {
            auto failure = runCase(caseSeed, 1);
            if (failure.has_value()) {
              *failure += " (case seed " + std::to_string(caseSeed) + ")";
            }
            return failure;
          }});
}

TEST_CASE("random scenes and random batches of mutations: the incremental "
          "display list equals a full rebuild after each batch",
          "[frame][property]")
{
  nacar::test_support::checkProperty(nacar::test_support::PropertySpec{
      .name = "frame incremental build after each batch",
      .seed = PROPERTY_SEED + 1U,
      .generate = [](Random& random) { return random.next(); },
      .check =
          [](std::uint64_t caseSeed) {
            auto failure = runCase(caseSeed, MAX_BATCH);
            if (failure.has_value()) {
              *failure += " (case seed " + std::to_string(caseSeed) + ")";
            }
            return failure;
          }});
}
