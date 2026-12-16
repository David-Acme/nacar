#include "property.hxx"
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
#include <nacar/layout/style.hxx>
#include <nacar/test/seeded-random.hxx>
#include <optional>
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
using nacar::scene::NodeInfo;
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
  std::vector<std::size_t> children{};
  float width = 0.0F;
  float height = 0.0F;
  bool visible = true;
  bool hitTestable = true;
  bool clipsChildren = false;
  bool alive = true;
};

struct Model
{
  std::vector<ModelNode> nodes{};
};

struct Geometry
{
  Frame frame{};
  Frame bounds{};
  Frame painted{};
};

struct Run
{
  Random& random;
  Scene scene;
  Model model{};
  std::vector<NodeHandle> removed{};
  Viewport viewport = VIEWPORTS[0];
  Viewport applied{};
  bool layoutRelevant = true;
  std::size_t changes = 0;
  std::vector<Frame> painted{};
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
  return normalized(Frame{left, top, right - left, bottom - top});
}

Frame clipRect(const Frame& bounds, const std::optional<Frame>& clip)
{
  return clip.has_value() ? intersectFrames(*clip, bounds) : normalized(bounds);
}

bool containsPoint(const Frame& frame, float x, float y)
{
  return !isEmptyFrame(frame) && x >= frame.x && x < frame.x + frame.width &&
         y >= frame.y && y < frame.y + frame.height;
}

void subtractRect(const Frame& piece, const Frame& cut, std::vector<Frame>& out)
{
  const auto pieceRight = piece.x + piece.width;
  const auto pieceBottom = piece.y + piece.height;
  const auto left = std::max(piece.x, cut.x);
  const auto top = std::max(piece.y, cut.y);
  const auto right = std::min(pieceRight, cut.x + cut.width);
  const auto bottom = std::min(pieceBottom, cut.y + cut.height);
  if (left >= right || top >= bottom) {
    out.push_back(piece);
    return;
  }
  if (top > piece.y) {
    out.push_back(Frame{piece.x, piece.y, piece.width, top - piece.y});
  }
  if (bottom < pieceBottom) {
    out.push_back(Frame{piece.x, bottom, piece.width, pieceBottom - bottom});
  }
  if (left > piece.x) {
    out.push_back(Frame{piece.x, top, left - piece.x, bottom - top});
  }
  if (right < pieceRight) {
    out.push_back(Frame{right, top, pieceRight - right, bottom - top});
  }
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
      subtractRect(piece, cut, next);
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

bool ancestorOrSelf(const Model& model, std::size_t ancestor, std::size_t index)
{
  for (auto current = index; current != NONE;
       current = model.nodes[current].parent) {
    if (current == ancestor) {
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
  siblings.erase(std::find(siblings.begin(), siblings.end(), index));
  model.nodes[index].parent = NONE;
}

void link(Model& model, std::size_t parent, std::size_t child,
          std::optional<std::size_t> before)
{
  auto& siblings = model.nodes[parent].children;
  auto position = siblings.end();
  if (before.has_value()) {
    position = std::find(siblings.begin(), siblings.end(), *before);
  }
  siblings.insert(position, child);
  model.nodes[child].parent = parent;
}

void kill(Model& model, std::size_t top, std::vector<NodeHandle>& removed)
{
  auto stack = std::vector<std::size_t>{top};
  while (!stack.empty()) {
    const auto index = stack.back();
    stack.pop_back();
    auto& node = model.nodes[index];
    node.alive = false;
    removed.push_back(node.handle);
    stack.insert(stack.end(), node.children.begin(), node.children.end());
  }
}

std::vector<std::size_t> attachedOrder(const Model& model)
{
  auto order = std::vector<std::size_t>{};
  auto stack = std::vector<std::size_t>{ROOT};
  while (!stack.empty()) {
    const auto index = stack.back();
    stack.pop_back();
    order.push_back(index);
    const auto& children = model.nodes[index].children;
    for (auto child = children.rbegin(); child != children.rend(); ++child) {
      stack.push_back(*child);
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
    std::optional<Frame> clipAbove{};
  };
  auto result = std::vector<Geometry>(model.nodes.size());
  const auto root = Frame{0.0F, 0.0F, viewport.width, viewport.height};
  result[ROOT].frame = root;
  result[ROOT].bounds = root;
  auto stack = std::vector<Pending>{Pending{.index = ROOT}};
  while (!stack.empty()) {
    const auto current = stack.back();
    stack.pop_back();
    const auto& node = model.nodes[current.index];
    const auto& geometry = result[current.index];
    const auto shown = current.shownAbove && node.visible;
    auto& painted = result[current.index].painted;
    painted = shown ? clipRect(geometry.bounds, current.clipAbove) : Frame{};
    const auto childClip =
        node.clipsChildren
            ? std::optional<Frame>{clipRect(geometry.bounds, current.clipAbove)}
            : current.clipAbove;
    auto offset = 0.0F;
    for (const auto child : node.children) {
      const auto& childNode = model.nodes[child];
      auto& childGeometry = result[child];
      childGeometry.frame =
          Frame{0.0F, offset, childNode.width, childNode.height};
      childGeometry.bounds =
          Frame{geometry.bounds.x, geometry.bounds.y + offset, childNode.width,
                childNode.height};
      offset += childNode.height;
      stack.push_back(
          Pending{.index = child, .shownAbove = shown, .clipAbove = childClip});
    }
  }
  return result;
}

std::optional<std::size_t> naiveHit(const Model& model,
                                    const std::vector<Geometry>& geometry,
                                    float x, float y)
{
  auto hit = std::optional<std::size_t>{};
  for (const auto index : attachedOrder(model)) {
    if (model.nodes[index].hitTestable &&
        containsPoint(geometry[index].painted, x, y)) {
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
                                       const nacar::ErrorDefinition& expected,
                                       std::string_view what)
{
  if (result.has_value()) {
    return std::string{what} + " succeeded but should fail";
  }
  if (!nacar::is(result.error(), expected)) {
    return std::string{what} + " failed with the wrong error";
  }
  return std::nullopt;
}

NodeHandle handleOf(const Run& run, std::size_t index)
{
  return run.model.nodes[index].handle;
}

void linkNode(Run& run, std::size_t parent, std::size_t child,
              std::optional<std::size_t> before)
{
  const auto oldParent = run.model.nodes[child].parent;
  const auto relevant = attached(run.model, parent) ||
                        (oldParent != NONE && attached(run.model, oldParent));
  run.layoutRelevant = run.layoutRelevant || relevant;
  detach(run.model, child);
  link(run.model, parent, child, before);
  run.changes += 1;
}

std::optional<std::string> grow(Run& run, bool attach)
{
  const auto parent = pickAlive(run.random, run.model);
  const auto kind = KINDS[run.random.below(KINDS.size())];
  const auto width = static_cast<float>(run.random.below(MAX_EXTENT + 1U));
  const auto height = static_cast<float>(run.random.below(MAX_EXTENT + 1U));
  auto created = run.scene.createNode(kind);
  if (!created) {
    return std::string{"createNode failed"};
  }
  if (auto failure =
          expectOk(run.scene.setStyle(*created, sizedStyle(width, height)),
                   "setStyle")) {
    return failure;
  }
  run.model.nodes.push_back(ModelNode{.handle = *created,
                                      .kind = kind,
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
    linkNode(run, parent, child, std::nullopt);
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
    return expectError(result, nacar::scene_errors::ALREADY_ATTACHED,
                       "appendChild");
  }
  if (ancestorOrSelf(run.model, child, parent)) {
    return expectError(result, nacar::scene_errors::CYCLE, "appendChild");
  }
  if (auto failure = expectOk(result, "appendChild")) {
    return failure;
  }
  linkNode(run, parent, child, std::nullopt);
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
    return expectError(result, nacar::scene_errors::NO_PARENT, "insertBefore");
  }
  if (run.model.nodes[child].parent != NONE) {
    return expectError(result, nacar::scene_errors::ALREADY_ATTACHED,
                       "insertBefore");
  }
  if (ancestorOrSelf(run.model, child, parent)) {
    return expectError(result, nacar::scene_errors::CYCLE, "insertBefore");
  }
  if (auto failure = expectOk(result, "insertBefore")) {
    return failure;
  }
  linkNode(run, parent, child, sibling);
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
  if (ancestorOrSelf(run.model, child, parent)) {
    return expectError(result, nacar::scene_errors::CYCLE, "reparent");
  }
  if (auto failure = expectOk(result, "reparent")) {
    return failure;
  }
  linkNode(run, parent, child, std::nullopt);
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
  kill(run.model, child, run.removed);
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
                      nacar::scene_errors::INVALID_NODE, "stale setVisible")) {
    return failure;
  }
  if (auto failure = expectError(run.scene.removeSubtree(handle),
                                 nacar::scene_errors::INVALID_NODE,
                                 "stale removeSubtree")) {
    return failure;
  }
  if (auto failure =
          expectError(run.scene.appendChild(run.scene.root(), handle),
                      nacar::scene_errors::INVALID_NODE, "stale appendChild")) {
    return failure;
  }
  return expectError(run.scene.info(handle), nacar::scene_errors::INVALID_NODE,
                     "stale info");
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

std::optional<std::string> checkStructure(const Scene& scene,
                                          const Model& model,
                                          const std::vector<Geometry>& geometry)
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
    const auto text = " (node " + std::to_string(index) + ")";
    const auto info = scene.info(node.handle);
    if (!info.has_value()) {
      return "a live node was rejected" + text;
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
      return "links or flags differ from the model" + text;
    }
    if (attached(model, index)) {
      if (!sameExact(info->frame, geometry[index].frame)) {
        return "layout frame differs from the child order" + text;
      }
      if (!sameExact(info->bounds, geometry[index].bounds)) {
        return "absolute bounds differ from the naive recomputation" + text;
      }
    }
  }
  return std::nullopt;
}

std::optional<std::string> checkDamage(const std::vector<Geometry>& geometry,
                                       std::span<const Frame> damage,
                                       const std::vector<Frame>& previous)
{
  for (auto index = std::size_t{0}; index < geometry.size(); ++index) {
    const auto old = index < previous.size() ? previous[index] : Frame{};
    const auto current = geometry[index].painted;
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

std::optional<std::string> checkHitTests(Run& run,
                                         const std::vector<Geometry>& geometry)
{
  for (auto test = std::size_t{0}; test < HIT_TESTS_PER_STEP; ++test) {
    const auto x = static_cast<float>(run.random.between(-10, 310));
    const auto y = static_cast<float>(run.random.between(-10, 310));
    const auto expected = naiveHit(run.model, geometry, x, y);
    const auto actual = run.scene.hitTest(Point{.x = x, .y = y});
    if (expected.has_value() != actual.has_value() ||
        (expected.has_value() && handleOf(run, *expected) != *actual)) {
      return "hit test at (" + std::to_string(x) + ", " + std::to_string(y) +
             ") differs from the naive scan";
    }
  }
  return std::nullopt;
}

std::optional<std::string> update(Run& run)
{
  if (run.random.below(10) == 0) {
    run.viewport = VIEWPORTS[run.random.below(VIEWPORTS.size())];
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
  const auto geometry = expectedGeometry(run.model, run.viewport);
  if (auto failure = checkStructure(run.scene, run.model, geometry)) {
    return failure;
  }
  if (auto failure = checkHitTests(run, geometry)) {
    return failure;
  }
  if (auto failure = checkDamage(geometry, damage, run.painted)) {
    return failure;
  }
  run.painted.clear();
  for (const auto& entry : geometry) {
    run.painted.push_back(entry.painted);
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
  auto run = Run{.random = random, .scene = std::move(*created)};
  run.model.nodes.push_back(
      ModelNode{.handle = run.scene.root(), .kind = NodeKind::group});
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
