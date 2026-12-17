#include "property.hxx"
#include "scene/geometry.hxx"
#include "scene/scene-errors.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::Frame;
using nacar::Length;
using nacar::LengthUnit;
using nacar::Style;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Point;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using nacar::test_support::PropertySpec;
using Random = nacar::test::SeededRandom;

constexpr auto NONE = std::numeric_limits<std::size_t>::max();
constexpr auto ROOT = std::size_t{0};
constexpr auto PROPERTY_SEED = std::uint64_t{20261216};
constexpr auto MAX_NODES = std::size_t{5000};
constexpr auto STEPS_PER_CASE = std::size_t{12};
constexpr auto OPERATIONS_PER_STEP = std::size_t{6};
constexpr auto HIT_TESTS_PER_STEP = std::size_t{6};
constexpr auto MAX_EXTENT = std::size_t{30};
constexpr auto KINDS = std::array<NodeKind, 4>{NodeKind::group, NodeKind::rect,
                                               NodeKind::text, NodeKind::image};
constexpr auto VIEWPORTS =
    std::array<Viewport, 3>{Viewport{.width = 200.0F, .height = 200.0F},
                            Viewport{.width = 120.0F, .height = 300.0F},
                            Viewport{.width = 300.0F, .height = 90.0F}};

struct ModelNode
{
  NodeHandle handle{};
  NodeKind kind = NodeKind::group;
  std::size_t parent = NONE;
  std::vector<std::size_t> children;
  float width = 0.0F;
  float height = 0.0F;
  bool visible = true;
  bool hitTestable = true;
  bool clipsChildren = false;
  bool alive = true;
};

struct Geometry
{
  Frame frame{};
  Frame bounds{};
  Frame painted{};
};

struct Model
{
  std::vector<ModelNode> nodes;
  std::vector<Geometry> geometry;
  std::vector<Frame> previous;
};

struct Link
{
  std::size_t parent = NONE;
  std::size_t child = NONE;
  std::optional<std::size_t> before = std::nullopt;
};

struct Pair
{
  std::size_t ancestor = NONE;
  std::size_t index = NONE;
};

struct ErrorCheck
{
  const nacar::ErrorDefinition& definition;
  std::string_view what;
};

struct Run
{
  Random& random;
  Scene scene;
  Model model{};
  std::vector<NodeHandle> removed;
  Viewport viewport = VIEWPORTS[0];
  Viewport applied{};
  bool layoutRelevant = true;
  std::size_t changes = 0;
};

Style sizedStyle(float width, float height)
{
  auto style = Style{};
  style.width = Length{.unit = LengthUnit::points, .value = width};
  style.height = Length{.unit = LengthUnit::points, .value = height};
  return style;
}

bool isEmptyFrame(const Frame& frame)
{
  return !(frame.width > 0.0F) || !(frame.height > 0.0F);
}

Frame normalized(const Frame& frame)
{
  return isEmptyFrame(frame) ? Frame{} : frame;
}

bool sameExact(const Frame& first, const Frame& second)
{
  return first.x == second.x && first.y == second.y &&
         first.width == second.width && first.height == second.height;
}

bool sameArea(const Frame& first, const Frame& second)
{
  return sameExact(normalized(first), normalized(second));
}

Frame intersectFrames(const Frame& first, const Frame& second)
{
  const auto left = std::max(first.x, second.x);
  const auto top = std::max(first.y, second.y);
  const auto right = std::min(first.x + first.width, second.x + second.width);
  const auto bottom =
      std::min(first.y + first.height, second.y + second.height);
  return normalized(Frame{.x = left,
                          .y = top,
                          .width = right - left,
                          .height = bottom - top});
}

Frame clipRect(const Frame& bounds, const std::optional<Frame>& clip)
{
  return clip.has_value() ? intersectFrames(*clip, bounds) : normalized(bounds);
}

bool containsPoint(const Frame& frame, const Point& point)
{
  return !isEmptyFrame(frame) && point.x >= frame.x &&
         point.x < frame.x + frame.width && point.y >= frame.y &&
         point.y < frame.y + frame.height;
}

std::vector<Frame> subtract(const Frame& piece, const Frame& cut)
{
  auto out = std::vector<Frame>{};
  const auto pieceRight = piece.x + piece.width;
  const auto pieceBottom = piece.y + piece.height;
  const auto left = std::max(piece.x, cut.x);
  const auto top = std::max(piece.y, cut.y);
  const auto right = std::min(pieceRight, cut.x + cut.width);
  const auto bottom = std::min(pieceBottom, cut.y + cut.height);
  if (left >= right || top >= bottom) {
    out.push_back(piece);
    return out;
  }
  if (top > piece.y) {
    out.push_back(Frame{.x = piece.x,
                        .y = piece.y,
                        .width = piece.width,
                        .height = top - piece.y});
  }
  if (bottom < pieceBottom) {
    out.push_back(Frame{.x = piece.x,
                        .y = bottom,
                        .width = piece.width,
                        .height = pieceBottom - bottom});
  }
  if (left > piece.x) {
    out.push_back(Frame{.x = piece.x,
                        .y = top,
                        .width = left - piece.x,
                        .height = bottom - top});
  }
  if (right < pieceRight) {
    out.push_back(Frame{.x = right,
                        .y = top,
                        .width = pieceRight - right,
                        .height = bottom - top});
  }
  return out;
}

bool covered(const Frame& target, std::span<const Frame> damage)
{
  if (isEmptyFrame(target)) {
    return true;
  }
  auto pieces = std::vector<Frame>{target};
  for (const auto& cut : damage) {
    auto next = std::vector<Frame>{};
    for (const auto& piece : pieces) {
      const auto parts = subtract(piece, cut);
      next.insert(next.end(), parts.begin(), parts.end());
    }
    pieces = std::move(next);
    if (pieces.empty()) {
      return true;
    }
  }
  return false;
}

bool attached(const Model& model, std::size_t index)
{
  auto current = index;
  while (model.nodes[current].parent != NONE) {
    current = model.nodes[current].parent;
  }
  return current == ROOT;
}

bool ancestorOrSelf(const Model& model, const Pair& pair)
{
  for (auto current = pair.index; current != NONE;
       current = model.nodes[current].parent) {
    if (current == pair.ancestor) {
      return true;
    }
  }
  return false;
}

std::size_t pickAlive(Random& random, const Model& model)
{
  while (true) {
    const auto index = random.below(model.nodes.size());
    if (model.nodes[index].alive) {
      return index;
    }
  }
}

std::size_t pickNonRoot(Random& random, const Model& model)
{
  auto candidates = std::vector<std::size_t>{};
  for (auto index = ROOT + 1; index < model.nodes.size(); ++index) {
    if (model.nodes[index].alive) {
      candidates.push_back(index);
    }
  }
  if (candidates.empty()) {
    return NONE;
  }
  return candidates[random.below(candidates.size())];
}

void detach(Model& model, std::size_t index)
{
  const auto parent = model.nodes[index].parent;
  if (parent == NONE) {
    return;
  }
  auto& siblings = model.nodes[parent].children;
  siblings.erase(std::ranges::find(siblings, index));
  model.nodes[index].parent = NONE;
}

void link(Model& model, const Link& placement)
{
  auto& siblings = model.nodes[placement.parent].children;
  auto position = siblings.end();
  if (placement.before.has_value()) {
    position = std::ranges::find(siblings, *placement.before);
  }
  siblings.insert(position, placement.child);
  model.nodes[placement.child].parent = placement.parent;
}

std::vector<std::size_t> attachedOrder(const Model& model)
{
  auto order = std::vector<std::size_t>{};
  auto stack = std::vector<std::size_t>{ROOT};
  while (!stack.empty()) {
    const auto index = stack.back();
    stack.pop_back();
    order.push_back(index);
    for (const auto child : std::views::reverse(model.nodes[index].children)) {
      stack.push_back(child);
    }
  }
  return order;
}

std::vector<Geometry> expectedGeometry(const Model& model, Viewport viewport)
{
  struct Pending
  {
    std::size_t index = 0;
    bool shownAbove = true;
    std::optional<Frame> clipAbove = std::nullopt;
  };
  auto result = std::vector<Geometry>(model.nodes.size());
  const auto root = Frame{.x = 0.0F,
                          .y = 0.0F,
                          .width = viewport.width,
                          .height = viewport.height};
  result[ROOT].frame = root;
  result[ROOT].bounds = root;
  auto stack = std::vector<Pending>{Pending{.index = ROOT}};
  while (!stack.empty()) {
    const auto current = stack.back();
    stack.pop_back();
    const auto& node = model.nodes[current.index];
    const auto origin = result[current.index].bounds;
    const auto shown = current.shownAbove && node.visible;
    result[current.index].painted =
        shown ? clipRect(origin, current.clipAbove) : Frame{};
    const auto childClip =
        node.clipsChildren
            ? std::optional<Frame>{clipRect(origin, current.clipAbove)}
            : current.clipAbove;
    auto offset = 0.0F;
    for (const auto child : node.children) {
      const auto& childNode = model.nodes[child];
      result[child].frame = Frame{.x = 0.0F,
                                  .y = offset,
                                  .width = childNode.width,
                                  .height = childNode.height};
      result[child].bounds = Frame{.x = origin.x,
                                   .y = origin.y + offset,
                                   .width = childNode.width,
                                   .height = childNode.height};
      offset += childNode.height;
      stack.push_back(
          Pending{.index = child, .shownAbove = shown, .clipAbove = childClip});
    }
  }
  return result;
}

struct HitOracle
{
  const Model& model;
  std::vector<std::size_t> order;
};

std::optional<std::size_t> naiveHit(const HitOracle& oracle, const Point& point)
{
  auto hit = std::optional<std::size_t>{};
  for (const auto index : oracle.order) {
    if (oracle.model.nodes[index].hitTestable &&
        containsPoint(oracle.model.geometry[index].painted, point)) {
      hit = index;
    }
  }
  return hit;
}

template <typename Value>
std::optional<std::string> expectOk(const nacar::Result<Value>& result,
                                    std::string_view what)
{
  if (!result.has_value()) {
    const auto* definition = result.error().definition;
    const auto code = definition == nullptr ? std::string{"none"}
                                            : std::string{definition->code};
    return std::string{what} + " failed with " + code + " but should succeed";
  }
  return std::nullopt;
}

template <typename Value>
std::optional<std::string> expectError(const nacar::Result<Value>& result,
                                       const ErrorCheck& check)
{
  if (result.has_value()) {
    return std::string{check.what} + " succeeded but should fail";
  }
  if (!nacar::is(result.error(), check.definition)) {
    return std::string{check.what} + " failed with the wrong error";
  }
  return std::nullopt;
}

NodeHandle handleOf(const Run& run, std::size_t index)
{
  return run.model.nodes[index].handle;
}

void linkNode(Run& run, const Link& placement)
{
  const auto oldParent = run.model.nodes[placement.child].parent;
  const auto relevant = attached(run.model, placement.parent) ||
                        (oldParent != NONE && attached(run.model, oldParent));
  run.layoutRelevant = run.layoutRelevant || relevant;
  detach(run.model, placement.child);
  link(run.model, placement);
  run.changes += 1;
}

void kill(Run& run, std::size_t top)
{
  auto stack = std::vector<std::size_t>{top};
  while (!stack.empty()) {
    const auto index = stack.back();
    stack.pop_back();
    auto& node = run.model.nodes[index];
    node.alive = false;
    run.removed.push_back(node.handle);
    stack.insert(stack.end(), node.children.begin(), node.children.end());
  }
}

std::optional<std::string> grow(Run& run, bool attach)
{
  const auto parent = pickAlive(run.random, run.model);
  const auto kind = KINDS.at(run.random.below(KINDS.size()));
  const auto width = static_cast<float>(run.random.below(MAX_EXTENT + 1U));
  const auto height = static_cast<float>(run.random.below(MAX_EXTENT + 1U));
  auto created = run.scene.createNode(kind);
  if (!created.has_value()) {
    return std::string{"createNode failed"};
  }
  if (auto failure =
          expectOk(run.scene.setStyle(*created, sizedStyle(width, height)),
                   "setStyle")) {
    return failure;
  }
  run.model.nodes.push_back(ModelNode{.handle = *created,
                                      .kind = kind,
                                      .children = {},
                                      .width = width,
                                      .height = height});
  run.changes += 1;
  if (attach) {
    const auto child = run.model.nodes.size() - 1U;
    if (auto failure = expectOk(run.scene.appendChild(handleOf(run, parent),
                                                      handleOf(run, child)),
                                "appendChild")) {
      return failure;
    }
    linkNode(run, Link{.parent = parent, .child = child});
  }
  return std::nullopt;
}

std::optional<std::string> appendOp(Run& run)
{
  const auto child = pickNonRoot(run.random, run.model);
  if (child == NONE) {
    return std::nullopt;
  }
  const auto parent = pickAlive(run.random, run.model);
  const auto result =
      run.scene.appendChild(handleOf(run, parent), handleOf(run, child));
  if (run.model.nodes[child].parent != NONE) {
    return expectError(result,
                       ErrorCheck{.definition =
                                      nacar::scene_errors::ALREADY_ATTACHED,
                                  .what = "appendChild"});
  }
  if (ancestorOrSelf(run.model, Pair{.ancestor = child, .index = parent})) {
    return expectError(result,
                       ErrorCheck{.definition = nacar::scene_errors::CYCLE,
                                  .what = "appendChild"});
  }
  if (auto failure = expectOk(result, "appendChild")) {
    return failure;
  }
  linkNode(run, Link{.parent = parent, .child = child});
  return std::nullopt;
}

std::optional<std::string> insertOp(Run& run)
{
  const auto child = pickNonRoot(run.random, run.model);
  if (child == NONE) {
    return std::nullopt;
  }
  const auto sibling = pickAlive(run.random, run.model);
  const auto parent = run.model.nodes[sibling].parent;
  const auto result =
      run.scene.insertBefore(handleOf(run, sibling), handleOf(run, child));
  if (parent == NONE) {
    return expectError(result,
                       ErrorCheck{.definition = nacar::scene_errors::NO_PARENT,
                                  .what = "insertBefore"});
  }
  if (run.model.nodes[child].parent != NONE) {
    return expectError(result,
                       ErrorCheck{.definition =
                                      nacar::scene_errors::ALREADY_ATTACHED,
                                  .what = "insertBefore"});
  }
  if (ancestorOrSelf(run.model, Pair{.ancestor = child, .index = parent})) {
    return expectError(result,
                       ErrorCheck{.definition = nacar::scene_errors::CYCLE,
                                  .what = "insertBefore"});
  }
  if (auto failure = expectOk(result, "insertBefore")) {
    return failure;
  }
  linkNode(run, Link{.parent = parent, .child = child, .before = sibling});
  return std::nullopt;
}

std::optional<std::string> reparentOp(Run& run)
{
  const auto child = pickNonRoot(run.random, run.model);
  if (child == NONE) {
    return std::nullopt;
  }
  const auto parent = pickAlive(run.random, run.model);
  const auto result =
      run.scene.reparent(handleOf(run, child), handleOf(run, parent));
  if (ancestorOrSelf(run.model, Pair{.ancestor = child, .index = parent})) {
    return expectError(result,
                       ErrorCheck{.definition = nacar::scene_errors::CYCLE,
                                  .what = "reparent"});
  }
  if (auto failure = expectOk(result, "reparent")) {
    return failure;
  }
  linkNode(run, Link{.parent = parent, .child = child});
  return std::nullopt;
}

std::optional<std::string> removeOp(Run& run)
{
  const auto child = pickNonRoot(run.random, run.model);
  if (child == NONE) {
    return std::nullopt;
  }
  const auto wasAttached = attached(run.model, child);
  if (auto failure = expectOk(run.scene.removeSubtree(handleOf(run, child)),
                              "removeSubtree")) {
    return failure;
  }
  run.layoutRelevant = run.layoutRelevant || wasAttached;
  detach(run.model, child);
  kill(run, child);
  run.changes += 1;
  return std::nullopt;
}

std::optional<std::string> styleOp(Run& run)
{
  const auto node = pickNonRoot(run.random, run.model);
  if (node == NONE) {
    return std::nullopt;
  }
  const auto width = static_cast<float>(run.random.below(MAX_EXTENT + 1U));
  const auto height = static_cast<float>(run.random.below(MAX_EXTENT + 1U));
  if (auto failure = expectOk(run.scene.setStyle(handleOf(run, node),
                                                 sizedStyle(width, height)),
                              "setStyle")) {
    return failure;
  }
  run.model.nodes[node].width = width;
  run.model.nodes[node].height = height;
  run.layoutRelevant = run.layoutRelevant || attached(run.model, node);
  run.changes += 1;
  return std::nullopt;
}

std::optional<std::string> paintOp(Run& run)
{
  const auto node = pickAlive(run.random, run.model);
  const auto handle = handleOf(run, node);
  const auto roll = run.random.below(4);
  if (roll == 0) {
    const auto visible = !run.model.nodes[node].visible;
    if (auto failure =
            expectOk(run.scene.setVisible(handle, visible), "setVisible")) {
      return failure;
    }
    run.model.nodes[node].visible = visible;
  }
  else if (roll == 1) {
    const auto clips = !run.model.nodes[node].clipsChildren;
    if (auto failure = expectOk(run.scene.setClipsChildren(handle, clips),
                                "setClipsChildren")) {
      return failure;
    }
    run.model.nodes[node].clipsChildren = clips;
  }
  else if (roll == 2) {
    const auto testable = !run.model.nodes[node].hitTestable;
    if (auto failure = expectOk(run.scene.setHitTestable(handle, testable),
                                "setHitTestable")) {
      return failure;
    }
    run.model.nodes[node].hitTestable = testable;
  }
  else {
    const auto fill =
        Color{.red = static_cast<std::uint8_t>(run.random.below(256))};
    if (auto failure = expectOk(run.scene.setFill(handle, fill), "setFill")) {
      return failure;
    }
  }
  run.changes += 1;
  return std::nullopt;
}

std::optional<std::string> staleOp(Run& run)
{
  if (run.removed.empty()) {
    return std::nullopt;
  }
  const auto handle = run.removed[run.random.below(run.removed.size())];
  if (auto failure =
          expectError(run.scene.setVisible(handle, true),
                      ErrorCheck{.definition =
                                     nacar::scene_errors::INVALID_NODE,
                                 .what = "stale setVisible"})) {
    return failure;
  }
  if (auto failure =
          expectError(run.scene.removeSubtree(handle),
                      ErrorCheck{.definition =
                                     nacar::scene_errors::INVALID_NODE,
                                 .what = "stale removeSubtree"})) {
    return failure;
  }
  if (auto failure =
          expectError(run.scene.appendChild(run.scene.root(), handle),
                      ErrorCheck{.definition =
                                     nacar::scene_errors::INVALID_NODE,
                                 .what = "stale appendChild"})) {
    return failure;
  }
  return expectError(run.scene.info(handle),
                     ErrorCheck{.definition = nacar::scene_errors::INVALID_NODE,
                                .what = "stale info"});
}

std::optional<std::string> mutate(Run& run)
{
  const auto operations = 1U + run.random.below(OPERATIONS_PER_STEP);
  for (auto operation = std::size_t{0}; operation < operations; ++operation) {
    const auto roll = run.random.below(100);
    auto failure = std::optional<std::string>{};
    if (roll < 15) {
      failure = grow(run, false);
    }
    else if (roll < 35) {
      failure = grow(run, true);
    }
    else if (roll < 45) {
      failure = insertOp(run);
    }
    else if (roll < 55) {
      failure = appendOp(run);
    }
    else if (roll < 63) {
      failure = reparentOp(run);
    }
    else if (roll < 68) {
      failure = removeOp(run);
    }
    else if (roll < 78) {
      failure = styleOp(run);
    }
    else if (roll < 92) {
      failure = paintOp(run);
    }
    else {
      failure = staleOp(run);
    }
    if (failure.has_value()) {
      return failure;
    }
  }
  return std::nullopt;
}

std::string nodeText(std::size_t index)
{
  return " (node " + std::to_string(index) + ")";
}

std::optional<std::string> checkStructure(const Scene& scene,
                                          const Model& model)
{
  auto live = std::size_t{0};
  for (const auto& node : model.nodes) {
    live += node.alive ? 1U : 0U;
  }
  if (scene.nodeCount() != live) {
    return "node count " + std::to_string(scene.nodeCount()) +
           " differs from the model " + std::to_string(live);
  }
  if (scene.layoutNodeCount() != live) {
    return "layout node count " + std::to_string(scene.layoutNodeCount()) +
           " differs from the model " + std::to_string(live);
  }
  const auto count = model.nodes.size();
  auto previous = std::vector<std::size_t>(count, NONE);
  auto next = std::vector<std::size_t>(count, NONE);
  for (auto parent = std::size_t{0}; parent < count; ++parent) {
    const auto& children = model.nodes[parent].children;
    for (auto position = std::size_t{0}; position < children.size();
         ++position) {
      if (position > 0U) {
        previous[children[position]] = children[position - 1U];
      }
      if (position + 1U < children.size()) {
        next[children[position]] = children[position + 1U];
      }
    }
  }
  const auto linkTo = [&model](std::size_t index) {
    return index == NONE ? std::optional<NodeHandle>{}
                         : std::optional<NodeHandle>{model.nodes[index].handle};
  };
  for (auto index = std::size_t{0}; index < count; ++index) {
    const auto& node = model.nodes[index];
    if (!node.alive) {
      continue;
    }
    const auto info = scene.info(node.handle);
    if (!info.has_value()) {
      return "a live node was rejected" + nodeText(index);
    }
    const auto expectedFirst = node.children.empty()
                                   ? std::optional<NodeHandle>{}
                                   : linkTo(node.children.front());
    const auto expectedLast = node.children.empty()
                                  ? std::optional<NodeHandle>{}
                                  : linkTo(node.children.back());
    if (info->kind != node.kind || info->visible != node.visible ||
        info->hitTestable != node.hitTestable ||
        info->clipsChildren != node.clipsChildren ||
        info->childCount != node.children.size() ||
        info->parent != linkTo(node.parent) ||
        info->firstChild != expectedFirst || info->lastChild != expectedLast ||
        info->previousSibling != linkTo(previous[index]) ||
        info->nextSibling != linkTo(next[index])) {
      return "links or flags differ from the model" + nodeText(index);
    }
    if (attached(model, index)) {
      const auto& expected = model.geometry[index];
      if (!sameExact(info->frame, expected.frame)) {
        return "layout frame differs from the child order" + nodeText(index);
      }
      if (!sameExact(info->bounds, expected.bounds)) {
        return "absolute bounds differ from the naive recomputation" +
               nodeText(index);
      }
    }
  }
  return std::nullopt;
}

std::optional<std::string> checkDamage(const Model& model,
                                       std::span<const Frame> damage)
{
  for (auto index = std::size_t{0}; index < model.geometry.size(); ++index) {
    const auto old =
        index < model.previous.size() ? model.previous[index] : Frame{};
    const auto current = model.geometry[index].painted;
    if (sameArea(old, current)) {
      continue;
    }
    if (!covered(old, damage) || !covered(current, damage)) {
      return "damage misses a changed node (node " + std::to_string(index) +
             ")";
    }
  }
  return std::nullopt;
}

std::optional<std::string> checkHitTests(Run& run)
{
  const auto oracle =
      HitOracle{.model = run.model, .order = attachedOrder(run.model)};
  for (auto test = std::size_t{0}; test < HIT_TESTS_PER_STEP; ++test) {
    const auto point =
        Point{.x = static_cast<float>(run.random.between(-10, 310)),
              .y = static_cast<float>(run.random.between(-10, 310))};
    const auto expected = naiveHit(oracle, point);
    const auto actual = run.scene.hitTest(point);
    if (expected.has_value() != actual.has_value() ||
        (expected.has_value() && handleOf(run, *expected) != *actual)) {
      return "hit test at (" + std::to_string(point.x) + ", " +
             std::to_string(point.y) + ") differs from the naive scan";
    }
  }
  return std::nullopt;
}

std::optional<std::string> update(Run& run)
{
  if (run.random.below(10) == 0) {
    run.viewport = VIEWPORTS.at(run.random.below(VIEWPORTS.size()));
  }
  const auto viewportChanged = run.viewport.width != run.applied.width ||
                               run.viewport.height != run.applied.height;
  const auto expectPass = run.layoutRelevant || viewportChanged;
  const auto before = run.scene.counters();
  const auto updated = run.scene.update(run.viewport);
  if (!updated.has_value()) {
    return std::string{"update failed"};
  }
  const auto damage = *updated;
  const auto after = run.scene.counters();
  if (after.layoutPasses - before.layoutPasses != (expectPass ? 1U : 0U)) {
    return "layout passes did not match the attached layout changes";
  }
  if (run.changes == 0U && !viewportChanged &&
      (!damage.empty() || after.nodesVisited != before.nodesVisited)) {
    return "an update with nothing dirty did work";
  }
  run.model.geometry = expectedGeometry(run.model, run.viewport);
  if (auto failure = checkStructure(run.scene, run.model)) {
    return failure;
  }
  if (auto failure = checkHitTests(run)) {
    return failure;
  }
  if (auto failure = checkDamage(run.model, damage)) {
    return failure;
  }
  run.model.previous.clear();
  for (const auto& entry : run.model.geometry) {
    run.model.previous.push_back(entry.painted);
  }
  run.applied = run.viewport;
  run.layoutRelevant = false;
  run.changes = 0U;
  return std::nullopt;
}

std::size_t chooseTarget(Random& random)
{
  const auto roll = random.below(100);
  if (roll < 50) {
    return 1U + random.below(40);
  }
  if (roll < 85) {
    return 41U + random.below(360);
  }
  return 401U + random.below(MAX_NODES - 400U);
}

std::optional<std::string> runCase(std::uint64_t caseSeed)
{
  auto random = Random{caseSeed};
  const auto target = chooseTarget(random);
  auto created = Scene::create();
  if (!created.has_value()) {
    return std::string{"create failed"};
  }
  auto run = Run{.random = random, .scene = std::move(*created), .removed = {}};
  run.model.nodes.push_back(ModelNode{.handle = run.scene.root(),
                                      .kind = NodeKind::group,
                                      .children = {}});
  while (run.scene.nodeCount() < target) {
    if (auto failure = grow(run, random.below(100) < 85)) {
      return failure;
    }
  }
  if (auto failure = update(run)) {
    return failure;
  }
  for (auto step = std::size_t{0}; step < STEPS_PER_CASE; ++step) {
    if (auto failure = mutate(run)) {
      return failure;
    }
    if (auto failure = update(run)) {
      return failure;
    }
  }
  return std::nullopt;
}
}

TEST_CASE("random scene trees match naive bounds, hit tests, damage and child "
          "order",
          "[scene][property]")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "scene tree mutations",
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
