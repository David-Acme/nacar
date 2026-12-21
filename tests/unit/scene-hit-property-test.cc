#include "base/memory/slot-map.hxx"
#include "property.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <nacar/layout/style.hxx>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nacar::scene
{
struct SceneTestAccess
{
  static std::optional<NodeHandle> linearHitTest(const Scene& scene,
                                                 Point point)
  {
    const auto top = scene.rootIndex();
    auto candidate = memory::NULL_INDEX;
    auto index = top;
    while (index != memory::NULL_INDEX) {
      const auto* node = scene.nodeAt(index);
      if (!node->visible) {
        index = scene.afterSubtree(top, index);
        continue;
      }
      if (node->hitTestable &&
          contains(clipped(node->bounds, node->clipFrame()), point)) {
        candidate = index;
      }
      const auto childClip = Scene::childClipOf(*node);
      const auto reachable =
          !childClip.has_value() || contains(*childClip, point);
      index = reachable ? scene.following(top, index)
                        : scene.afterSubtree(top, index);
    }
    if (candidate == memory::NULL_INDEX) {
      return std::nullopt;
    }
    return scene.handleOf(candidate);
  }

  static bool subtreeEdgesExact(const Scene& scene)
  {
    auto order = std::vector<std::uint32_t>{};
    auto pending = std::vector<std::uint32_t>{scene.rootIndex()};
    while (!pending.empty()) {
      const auto index = pending.back();
      pending.pop_back();
      order.push_back(index);
      for (auto child = scene.nodeAt(index)->firstChild;
           child != memory::NULL_INDEX; child = scene.nodeAt(child)->next) {
        pending.push_back(child);
      }
    }
    auto expected = std::map<std::uint32_t, Edges>{};
    for (auto position = order.size(); position > 0; --position) {
      const auto index = order[position - 1];
      const auto* node = scene.nodeAt(index);
      auto below = EMPTY_EDGES;
      for (auto child = node->firstChild; child != memory::NULL_INDEX;
           child = scene.nodeAt(child)->next) {
        below = unite(below, expected[child]);
      }
      const auto childClip = Scene::childClipOf(*node);
      const auto reachable =
          childClip.has_value() ? edgesOf(*childClip) : UNBOUNDED_EDGES;
      expected[index] = unite(edgesOf(clipped(node->bounds, node->clipFrame())),
                              intersect(below, reachable));
      if (node->subtree != expected[index]) {
        return false;
      }
    }
    return true;
  }
};
}

namespace
{
using nacar::Length;
using nacar::LengthUnit;
using nacar::PositionType;
using nacar::Style;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Point;
using nacar::scene::Scene;
using nacar::scene::SceneTestAccess;
using nacar::scene::Viewport;
using nacar::test_support::PropertySpec;
using Random = nacar::test::SeededRandom;

constexpr auto PROPERTY_SEED = std::uint64_t{20261217};
constexpr auto MAX_NODES = std::size_t{160};
constexpr auto STEPS_PER_CASE = std::size_t{40};
constexpr auto POINTS_PER_STEP = std::size_t{16};
constexpr auto SPAN_LOW = std::int64_t{-20};
constexpr auto SPAN_HIGH = std::int64_t{220};
constexpr auto MAX_SIZE = std::int64_t{120};
constexpr auto KINDS = std::array<NodeKind, 4>{NodeKind::group, NodeKind::rect,
                                               NodeKind::text, NodeKind::image};
constexpr auto VIEWPORTS =
    std::array<Viewport, 3>{Viewport{.width = 200.0F, .height = 200.0F},
                            Viewport{.width = 120.0F, .height = 300.0F},
                            Viewport{.width = 300.0F, .height = 90.0F}};

struct World
{
  Scene scene;
  Random& random;
  std::vector<NodeHandle> live;
};

float coordinate(Random& random)
{
  return static_cast<float>(random.between(SPAN_LOW, SPAN_HIGH));
}

Style boxStyle(Random& random)
{
  auto style = Style{};
  style.positionType = PositionType::absolute;
  style.width =
      Length{.unit = LengthUnit::points,
             .value = static_cast<float>(random.between(0, MAX_SIZE))};
  style.height =
      Length{.unit = LengthUnit::points,
             .value = static_cast<float>(random.between(0, MAX_SIZE))};
  style.inset.left =
      Length{.unit = LengthUnit::points, .value = coordinate(random)};
  style.inset.top =
      Length{.unit = LengthUnit::points, .value = coordinate(random)};
  return style;
}

NodeHandle pick(World& world)
{
  return world.live[world.random.below(world.live.size())];
}

std::vector<NodeHandle> attachedNodes(const World& world)
{
  auto attached = std::vector<NodeHandle>{};
  auto pending = std::vector<NodeHandle>{world.scene.root()};
  while (!pending.empty()) {
    const auto handle = pending.back();
    pending.pop_back();
    attached.push_back(handle);
    const auto info = world.scene.info(handle);
    for (auto child = info->firstChild; child.has_value();) {
      pending.push_back(*child);
      child = world.scene.info(*child)->nextSibling;
    }
  }
  return attached;
}

NodeHandle pickParent(World& world)
{
  const auto attached = attachedNodes(world);
  if (world.random.below(10) < 8) {
    return attached[world.random.below(attached.size())];
  }
  return pick(world);
}

std::optional<std::string> expectOk(bool ok, std::string_view what)
{
  if (!ok) {
    return std::string{what} + " failed but the scene accepted the call before";
  }
  return std::nullopt;
}

void dropRemoved(World& world)
{
  std::erase_if(world.live, [&world](NodeHandle handle) {
    return !world.scene.info(handle).has_value();
  });
}

std::optional<std::string> createOp(World& world)
{
  if (world.live.size() >= MAX_NODES) {
    return std::nullopt;
  }
  const auto created =
      world.scene.createNode(KINDS.at(world.random.below(KINDS.size())));
  if (!created.has_value()) {
    return std::string{"createNode failed"};
  }
  world.live.push_back(*created);
  return std::nullopt;
}

std::optional<std::string> attachOp(World& world)
{
  auto detached = std::vector<NodeHandle>{};
  for (const auto handle : world.live) {
    const auto info = world.scene.info(handle);
    if (info.has_value() && !info->parent.has_value() &&
        handle != world.scene.root()) {
      detached.push_back(handle);
    }
  }
  if (detached.empty()) {
    return std::nullopt;
  }
  const auto child = detached[world.random.below(detached.size())];
  const auto parent = pickParent(world);
  const auto parentInfo = world.scene.info(parent);
  if (!parentInfo.has_value()) {
    return std::nullopt;
  }
  if (parentInfo->firstChild.has_value() && world.random.below(2) == 0) {
    static_cast<void>(world.scene.insertBefore(*parentInfo->firstChild, child));
  }
  else {
    static_cast<void>(world.scene.appendChild(parent, child));
  }
  return std::nullopt;
}

std::optional<std::string> reparentOp(World& world)
{
  const auto child = pick(world);
  if (child == world.scene.root()) {
    return std::nullopt;
  }
  static_cast<void>(world.scene.reparent(child, pickParent(world)));
  return std::nullopt;
}

std::optional<std::string> removeOp(World& world)
{
  const auto node = pick(world);
  if (node == world.scene.root() || world.random.below(4) != 0) {
    return std::nullopt;
  }
  if (auto failure = expectOk(world.scene.removeSubtree(node).has_value(),
                              "removeSubtree")) {
    return failure;
  }
  dropRemoved(world);
  return std::nullopt;
}

std::optional<std::string> styleOp(World& world)
{
  const auto node = pick(world);
  return expectOk(world.scene.setStyle(node, boxStyle(world.random))
                      .has_value(),
                  "setStyle");
}

std::optional<std::string> flagOp(World& world)
{
  const auto node = pick(world);
  const auto roll = world.random.below(3);
  if (roll == 0) {
    const auto info = world.scene.info(node);
    if (!info.has_value()) {
      return std::string{"info failed"};
    }
    return expectOk(world.scene.setVisible(node, !info->visible).has_value(),
                    "setVisible");
  }
  if (roll == 1) {
    const auto info = world.scene.info(node);
    if (!info.has_value()) {
      return std::string{"info failed"};
    }
    return expectOk(world.scene.setHitTestable(node, !info->hitTestable)
                        .has_value(),
                    "setHitTestable");
  }
  const auto info = world.scene.info(node);
  if (!info.has_value()) {
    return std::string{"info failed"};
  }
  return expectOk(world.scene.setClipsChildren(node, !info->clipsChildren)
                      .has_value(),
                  "setClipsChildren");
}

std::optional<std::string> mutate(World& world)
{
  const auto roll = world.random.below(100);
  if (roll < 8) {
    return createOp(world);
  }
  if (roll < 22) {
    return attachOp(world);
  }
  if (roll < 32) {
    return reparentOp(world);
  }
  if (roll < 38) {
    return removeOp(world);
  }
  if (roll < 60) {
    return styleOp(world);
  }
  if (roll < 80) {
    return flagOp(world);
  }
  if (roll < 88) {
    const auto node = pick(world);
    return expectOk(world.scene
                        .setFill(node, Color{.red = static_cast<std::uint8_t>(
                                                 world.random.below(256))})
                        .has_value(),
                    "setFill");
  }
  const auto viewport = VIEWPORTS.at(world.random.below(VIEWPORTS.size()));
  return expectOk(world.scene.update(viewport).has_value(), "update");
}

float stepped(float value, int direction)
{
  return std::nextafter(value, direction < 0 ? -INFINITY : INFINITY);
}

Point edgePoint(World& world)
{
  const auto info = world.scene.info(pick(world));
  if (!info.has_value()) {
    return Point{.x = coordinate(world.random), .y = coordinate(world.random)};
  }
  const auto& bounds = info->bounds;
  const auto right = bounds.x + bounds.width;
  const auto bottom = bounds.y + bounds.height;
  const auto xs = std::array<float, 6>{bounds.x,
                                       stepped(bounds.x, -1),
                                       stepped(bounds.x, 1),
                                       right,
                                       stepped(right, -1),
                                       stepped(right, 1)};
  const auto ys = std::array<float, 6>{bounds.y,
                                       stepped(bounds.y, -1),
                                       stepped(bounds.y, 1),
                                       bottom,
                                       stepped(bottom, -1),
                                       stepped(bottom, 1)};
  return Point{.x = xs.at(world.random.below(xs.size())),
               .y = ys.at(world.random.below(ys.size()))};
}

std::optional<std::string> sameAnswer(const World& world, Point point)
{
  const auto expected = SceneTestAccess::linearHitTest(world.scene, point);
  const auto actual = world.scene.hitTest(point);
  if (expected == actual) {
    return std::nullopt;
  }
  return "hit test at (" + std::to_string(point.x) + ", " +
         std::to_string(point.y) + ") differs from the linear scan";
}

std::optional<std::string> check(World& world)
{
  if (!SceneTestAccess::subtreeEdgesExact(world.scene)) {
    return std::string{"subtree bounds differ from their recomputed value"};
  }
  for (auto test = std::size_t{0}; test < POINTS_PER_STEP; ++test) {
    const auto point = test % 2U == 0U ? Point{.x = coordinate(world.random),
                                               .y = coordinate(world.random)}
                                       : edgePoint(world);
    if (auto failure = sameAnswer(world, point)) {
      return failure;
    }
  }
  return std::nullopt;
}

std::optional<std::string> runCase(std::uint64_t caseSeed)
{
  auto random = Random{caseSeed};
  auto created = Scene::create();
  if (!created.has_value()) {
    return std::string{"create failed"};
  }
  auto world =
      World{.scene = std::move(*created), .random = random, .live = {}};
  world.live.push_back(world.scene.root());
  const auto target = 1U + random.below(MAX_NODES - 1U);
  while (world.live.size() < target) {
    if (auto failure = createOp(world)) {
      return failure;
    }
    if (auto failure = attachOp(world)) {
      return failure;
    }
  }
  for (auto step = std::size_t{0}; step < STEPS_PER_CASE; ++step) {
    if (auto failure = mutate(world)) {
      return failure;
    }
    if (auto failure = check(world)) {
      return failure;
    }
  }
  return std::nullopt;
}
}

TEST_CASE("hit tests match the linear scan and subtree bounds stay exact under "
          "random mutations",
          "[scene][property][hit]")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "scene hit tests against the linear scan",
                   .seed = PROPERTY_SEED,
                   .generate = [](Random& random) { return random.next(); },
                   .check =
                       [](std::uint64_t caseSeed) {
                         auto failure = runCase(caseSeed);
                         if (failure.has_value()) {
                           *failure +=
                               " (case seed " + std::to_string(caseSeed) + ")";
                         }
                         return failure;
                       }});
}
