#include "base/memory/slot-map.hxx"
#include "scene/damage.hxx"
#include "scene/geometry.hxx"
#include "scene/scene-errors.hxx"
#include "scene/scene.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <tl/expected.hpp>
#include <vector>

namespace nacar::scene
{
Result<void> Scene::appendChild(NodeHandle parentHandle, NodeHandle childHandle)
{
  const auto parent = indexOf(parentHandle);
  if (!parent) {
    return tl::unexpected(parent.error());
  }
  const auto child = indexOf(childHandle);
  if (!child) {
    return tl::unexpected(child.error());
  }
  if (*child == rootIndex()) {
    return fail(scene_errors::ROOT_FIXED);
  }
  if (nodeAt(*child)->parent != memory::NULL_INDEX) {
    return fail(scene_errors::ALREADY_ATTACHED);
  }
  if (isAncestorOrSelf(*child, *parent)) {
    return fail(scene_errors::CYCLE);
  }
  return attach(Attachment{.parent = *parent,
                           .child = *child,
                           .before = memory::NULL_INDEX,
                           .position = nodeAt(*parent)->childCount});
}

Result<void> Scene::insertBefore(NodeHandle siblingHandle,
                                 NodeHandle childHandle)
{
  const auto sibling = indexOf(siblingHandle);
  if (!sibling) {
    return tl::unexpected(sibling.error());
  }
  const auto child = indexOf(childHandle);
  if (!child) {
    return tl::unexpected(child.error());
  }
  if (*child == rootIndex()) {
    return fail(scene_errors::ROOT_FIXED);
  }
  const auto parent = nodeAt(*sibling)->parent;
  if (parent == memory::NULL_INDEX) {
    return fail(scene_errors::NO_PARENT);
  }
  if (nodeAt(*child)->parent != memory::NULL_INDEX) {
    return fail(scene_errors::ALREADY_ATTACHED);
  }
  if (isAncestorOrSelf(*child, parent)) {
    return fail(scene_errors::CYCLE);
  }
  return attach(Attachment{.parent = parent,
                           .child = *child,
                           .before = *sibling,
                           .position = positionOf(parent, *sibling)});
}

Result<void> Scene::reparent(NodeHandle childHandle, NodeHandle parentHandle)
{
  const auto child = indexOf(childHandle);
  if (!child) {
    return tl::unexpected(child.error());
  }
  const auto parent = indexOf(parentHandle);
  if (!parent) {
    return tl::unexpected(parent.error());
  }
  if (*child == rootIndex()) {
    return fail(scene_errors::ROOT_FIXED);
  }
  if (isAncestorOrSelf(*child, *parent)) {
    return fail(scene_errors::CYCLE);
  }
  if (nodeAt(*child)->parent == memory::NULL_INDEX) {
    return attach(Attachment{.parent = *parent,
                             .child = *child,
                             .before = memory::NULL_INDEX,
                             .position = nodeAt(*parent)->childCount});
  }
  return moveSubtree(*child, *parent);
}

Result<void> Scene::removeSubtree(NodeHandle handle)
{
  const auto index = indexOf(handle);
  if (!index) {
    return tl::unexpected(index.error());
  }
  if (*index == rootIndex()) {
    return fail(scene_errors::ROOT_FIXED);
  }
  auto order = std::vector<std::uint32_t>{};
  collectSubtree(*index, order);
  for (const auto node : order) {
    addDamage(pending_, paintedArea(presentationOf(node)));
    markDisplay(node);
  }
  displayShape_ = true;
  const auto parent = nodeAt(*index)->parent;
  const auto layout = nodeAt(*index)->layout;
  if (parent != memory::NULL_INDEX) {
    const auto detached = layout_->removeChild(nodeAt(parent)->layout, layout);
    if (!detached) {
      return tl::unexpected(detached.error());
    }
    unlink(*index);
    refreshSubtreeEdgesUp(parent);
    markLayout(parent);
  }
  else {
    const auto rootLayout = nodeAt(rootIndex())->layout;
    const auto placed = layout_->insertChild(
        ChildPlacement{.parent = rootLayout, .child = layout, .index = 0});
    if (!placed) {
      return tl::unexpected(placed.error());
    }
    const auto detached = layout_->removeChild(rootLayout, layout);
    if (!detached) {
      return tl::unexpected(detached.error());
    }
  }
  for (const auto node : order) {
    fills_.erase(node);
    opacities_.erase(node);
    borders_.erase(node);
    corners_.erase(node);
    if (const auto* resource = resources_.find(node); resource != nullptr) {
      releaseResource(*resource);
    }
    resources_.erase(node);
    measures_.erase(node);
    extents_.erase(node);
    inks_.erase(node);
    nodes_.erase(handleOf(node).slot);
  }
  return {};
}

Result<void> Scene::attach(const Attachment& attachment)
{
  const auto placed = layout_->insertChild(
      ChildPlacement{.parent = nodeAt(attachment.parent)->layout,
                     .child = nodeAt(attachment.child)->layout,
                     .index = attachment.position});
  if (!placed) {
    return tl::unexpected(placed.error());
  }
  if (attachment.before == memory::NULL_INDEX) {
    linkLast(attachment.parent, attachment.child);
  }
  else {
    linkBefore(attachment);
  }
  refreshSubtreeEdges(attachment.child);
  growSubtreeEdgesUp(attachment.parent, nodeAt(attachment.child)->subtree);
  markLayoutSubtree(attachment.child);
  markLayout(attachment.parent);
  markDisplaySubtree(attachment.child);
  displayShape_ = true;
  return {};
}

Result<void> Scene::moveSubtree(std::uint32_t child, std::uint32_t parent)
{
  auto order = std::vector<std::uint32_t>{};
  collectSubtree(child, order);
  markDisplaySubtree(child);
  displayShape_ = true;
  auto styles = std::vector<Style>{};
  styles.reserve(order.size());
  for (const auto node : order) {
    auto style = layout_->style(nodeAt(node)->layout);
    if (!style) {
      return tl::unexpected(style.error());
    }
    styles.push_back(*style);
  }
  if (!isAttached(parent)) {
    for (const auto node : order) {
      addDamage(pending_, paintedArea(presentationOf(node)));
      nodeAt(node)->shown = false;
    }
  }

  const auto oldParent = nodeAt(child)->parent;
  const auto detached =
      layout_->removeChild(nodeAt(oldParent)->layout, nodeAt(child)->layout);
  if (!detached) {
    return tl::unexpected(detached.error());
  }
  unlink(child);
  refreshSubtreeEdgesUp(oldParent);
  markLayout(oldParent);

  const auto position = nodeAt(parent)->childCount;
  linkLast(parent, child);
  refreshSubtreeEdges(child);
  growSubtreeEdgesUp(parent, nodeAt(child)->subtree);
  for (auto cursor = std::size_t{0}; cursor < order.size(); ++cursor) {
    const auto layout = layout_->createNode();
    nodeAt(order[cursor])->layout = layout;
    const auto styled = layout_->setStyle(layout, styles[cursor]);
    if (!styled) {
      return tl::unexpected(styled.error());
    }
    if (const auto* measure = measures_.find(order[cursor]);
        measure != nullptr) {
      const auto measuring = layout_->setMeasure(layout, *measure);
      if (!measuring) {
        return tl::unexpected(measuring.error());
      }
    }
  }

  const auto placed =
      layout_->insertChild(ChildPlacement{.parent = nodeAt(parent)->layout,
                                          .child = nodeAt(child)->layout,
                                          .index = position});
  if (!placed) {
    return tl::unexpected(placed.error());
  }
  for (const auto node : order) {
    auto slot = std::size_t{0};
    for (auto grandchild = nodeAt(node)->firstChild;
         grandchild != memory::NULL_INDEX;
         grandchild = nodeAt(grandchild)->next) {
      const auto inserted = layout_->insertChild(
          ChildPlacement{.parent = nodeAt(node)->layout,
                         .child = nodeAt(grandchild)->layout,
                         .index = slot});
      if (!inserted) {
        return tl::unexpected(inserted.error());
      }
      slot += 1;
    }
  }
  markLayoutSubtree(child);
  markLayout(parent);
  if (isAttached(parent)) {
    markPaintSubtree(child);
  }
  return {};
}

void Scene::collectSubtree(std::uint32_t index,
                           std::vector<std::uint32_t>& order) const
{
  for (auto node = index; node != memory::NULL_INDEX;
       node = following(index, node)) {
    order.push_back(node);
  }
}

bool Scene::isAncestorOrSelf(std::uint32_t ancestor, std::uint32_t index) const
{
  for (auto current = index; current != memory::NULL_INDEX;
       current = nodeAt(current)->parent) {
    if (current == ancestor) {
      return true;
    }
  }
  return false;
}

std::uint32_t Scene::positionOf(std::uint32_t parent,
                                std::uint32_t sibling) const
{
  auto position = std::uint32_t{0};
  for (auto child = nodeAt(parent)->firstChild; child != sibling;
       child = nodeAt(child)->next) {
    position += 1;
  }
  return position;
}

std::uint32_t Scene::following(std::uint32_t top, std::uint32_t index) const
{
  const auto* node = nodeAt(index);
  if (node->firstChild != memory::NULL_INDEX) {
    return node->firstChild;
  }
  return afterSubtree(top, index);
}

std::uint32_t Scene::afterSubtree(std::uint32_t top, std::uint32_t index) const
{
  auto current = index;
  while (current != top) {
    const auto* node = nodeAt(current);
    if (node->next != memory::NULL_INDEX) {
      return node->next;
    }
    current = node->parent;
  }
  return memory::NULL_INDEX;
}

std::optional<Frame> Scene::childClipOf(const Node& node)
{
  if (node.clipsChildren) {
    return clipped(node.bounds, node.clipFrame());
  }
  return node.clipFrame();
}

void Scene::linkLast(std::uint32_t parent, std::uint32_t child)
{
  auto* owner = nodeAt(parent);
  auto* added = nodeAt(child);
  added->parent = parent;
  added->previous = owner->lastChild;
  added->next = memory::NULL_INDEX;
  if (owner->lastChild != memory::NULL_INDEX) {
    nodeAt(owner->lastChild)->next = child;
  }
  else {
    owner->firstChild = child;
  }
  owner->lastChild = child;
  owner->childCount += 1;
}

void Scene::linkBefore(const Attachment& attachment)
{
  auto* owner = nodeAt(attachment.parent);
  auto* after = nodeAt(attachment.before);
  auto* added = nodeAt(attachment.child);
  added->parent = attachment.parent;
  added->next = attachment.before;
  added->previous = after->previous;
  if (after->previous != memory::NULL_INDEX) {
    nodeAt(after->previous)->next = attachment.child;
  }
  else {
    owner->firstChild = attachment.child;
  }
  after->previous = attachment.child;
  owner->childCount += 1;
}

void Scene::unlink(std::uint32_t index)
{
  auto* removed = nodeAt(index);
  auto* owner = nodeAt(removed->parent);
  if (removed->previous != memory::NULL_INDEX) {
    nodeAt(removed->previous)->next = removed->next;
  }
  else {
    owner->firstChild = removed->next;
  }
  if (removed->next != memory::NULL_INDEX) {
    nodeAt(removed->next)->previous = removed->previous;
  }
  else {
    owner->lastChild = removed->previous;
  }
  owner->childCount -= 1;
  removed->parent = memory::NULL_INDEX;
  removed->previous = memory::NULL_INDEX;
  removed->next = memory::NULL_INDEX;
}
}
