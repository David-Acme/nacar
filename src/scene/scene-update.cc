#include "base/memory/slot-map.hxx"
#include "scene/damage.hxx"
#include "scene/geometry.hxx"
#include "scene/scene-errors.hxx"
#include "scene/scene.hxx"

#include <cmath>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <optional>
#include <span>
#include <tl/expected.hpp>

namespace nacar::scene
{
namespace
{
bool isNonNegativeSize(float value)
{
  return std::isfinite(value) && value >= 0.0F;
}

bool sameClip(const std::optional<Frame>& first,
              const std::optional<Frame>& second)
{
  if (first.has_value() != second.has_value()) {
    return false;
  }
  return !first.has_value() || sameFrame(*first, *second);
}
}

Result<std::span<const Frame>> Scene::update(const Viewport& viewport)
{
  if (!isNonNegativeSize(viewport.width) ||
      !isNonNegativeSize(viewport.height)) {
    return fail(scene_errors::INVALID_VIEWPORT);
  }
  damage_.assign(pending_.begin(), pending_.end());
  if (viewport.width != viewport_.width ||
      viewport.height != viewport_.height) {
    viewport_ = viewport;
    markLayout(rootIndex());
  }
  if (!layoutDirty_.empty()) {
    counters_.layoutPasses += 1;
    const auto computed =
        layout_->compute(ComputeOptions{.root = nodeAt(rootIndex())->layout,
                                        .availableWidth = viewport.width,
                                        .availableHeight = viewport.height});
    if (!computed) {
      return tl::unexpected(computed.error());
    }
    const auto top = rootIndex();
    for (auto index = top; index != memory::NULL_INDEX;
         index = following(top, index)) {
      const auto refreshed = refreshNode(index);
      if (!refreshed) {
        if (edgesPending_) {
          refreshMarkedEdges();
        }
        return tl::unexpected(refreshed.error());
      }
    }
    if (edgesPending_) {
      refreshMarkedEdges();
    }
    for (const auto index : layoutDirty_) {
      if (auto* node = nodeAt(index); node != nullptr) {
        node->layoutDirty = false;
      }
    }
    layoutDirty_.clear();
  }
  else if (!paintDirty_.empty()) {
    const auto refreshed = refreshPaintDirty();
    if (edgesPending_) {
      refreshMarkedEdges();
    }
    if (!refreshed) {
      return tl::unexpected(refreshed.error());
    }
  }
  for (const auto index : paintDirty_) {
    if (auto* node = nodeAt(index); node != nullptr) {
      node->paintDirty = false;
    }
  }
  paintDirty_.clear();
  pending_.clear();
  return std::span<const Frame>{damage_};
}

Result<void> Scene::refreshNode(std::uint32_t index)
{
  auto* node = nodeAt(index);
  const auto layout = layout_->nodeLayout(node->layout);
  if (!layout) {
    return tl::unexpected(layout.error());
  }
  counters_.nodesVisited += 1;
  auto origin = Point{};
  auto ownerShown = true;
  auto inheritedClip = std::optional<Frame>{};
  if (node->parent != memory::NULL_INDEX) {
    const auto* owner = nodeAt(node->parent);
    origin = Point{.x = owner->bounds.x, .y = owner->bounds.y};
    ownerShown = owner->shown;
    inheritedClip = childClipOf(*owner);
  }
  const auto previous = paintedArea(presentationOf(index));
  const auto priorBounds = node->bounds;
  const auto priorClip = node->clipFrame();
  const auto priorShown = node->shown;
  const auto bounds = Frame{.x = origin.x + layout->frame.x,
                            .y = origin.y + layout->frame.y,
                            .width = layout->frame.width,
                            .height = layout->frame.height};
  if (!sameFrame(node->bounds, bounds)) {
    node->bounds = bounds;
    markDisplay(index);
    if (node->clipsChildren) {
      markDisplaySubtree(index);
    }
  }
  node->setClipFrame(inheritedClip);
  if (!sameFrame(priorBounds, node->bounds) ||
      !sameClip(priorClip, node->clipFrame())) {
    markEdgesDirty(index);
  }
  node->shown = ownerShown && node->visible;
  const auto resized = priorBounds.width != node->bounds.width ||
                       priorBounds.height != node->bounds.height;
  const auto stale =
      node->paintDirty || resized || inks_.find(index) == nullptr;
  if (const auto inked = refreshInk(index, stale); !inked) {
    return tl::unexpected(inked.error());
  }
  const auto painted = paintedArea(presentationOf(index));
  const auto moved = !sameFrame(priorBounds, node->bounds) ||
                     !sameClip(priorClip, node->clipFrame()) ||
                     priorShown != node->shown;
  if (node->paintDirty || moved) {
    addDamage(damage_, previous);
    addDamage(damage_, painted);
  }
  return {};
}

Result<void> Scene::refreshInk(std::uint32_t index, bool stale)
{
  const auto* extent = extents_.find(index);
  if (extent == nullptr || !stale) {
    return {};
  }
  const auto ink =
      extent->callback(extent->context,
                       PaintExtentRequest{.key = extent->key,
                                          .bounds = nodeAt(index)->bounds});
  if (!ink) {
    return tl::unexpected(ink.error());
  }
  if (!std::isfinite(ink->x) || !std::isfinite(ink->y) ||
      !std::isfinite(ink->width) || !std::isfinite(ink->height)) {
    return fail(scene_errors::INVALID_EXTENT);
  }
  inks_.assign(index, *ink);
  return {};
}

Result<void> Scene::refreshPaintDirty()
{
  for (const auto index : paintDirty_) {
    auto* node = nodeAt(index);
    if (node == nullptr || !node->paintDirty) {
      continue;
    }
    counters_.nodesVisited += 1;
    auto top = index;
    auto shown = node->visible;
    auto clip = std::optional<Frame>{};
    for (auto ancestor = node->parent; ancestor != memory::NULL_INDEX;
         ancestor = nodeAt(ancestor)->parent) {
      const auto* owner = nodeAt(ancestor);
      top = ancestor;
      shown = shown && owner->visible;
      if (owner->clipsChildren) {
        clip = clipped(owner->bounds, clip);
      }
    }
    shown = shown && top == rootIndex();
    const auto previous = paintedArea(presentationOf(index));
    if (top == rootIndex() && !sameClip(node->clipFrame(), clip)) {
      markEdgesDirty(index);
    }
    node->paintDirty = false;
    node->shown = shown;
    node->setClipFrame(clip);
    if (const auto inked = refreshInk(index, true); !inked) {
      return tl::unexpected(inked.error());
    }
    addDamage(damage_, previous);
    addDamage(damage_, paintedArea(presentationOf(index)));
  }
  return {};
}
}
