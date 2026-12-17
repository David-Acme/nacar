#include "scene/scene.hxx"

#include "base/memory/slot-map.hxx"
#include "scene/component-table.hxx"
#include "scene/damage.hxx"
#include "scene/geometry.hxx"
#include "scene/scene-errors.hxx"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/measure.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <tl/expected.hpp>

namespace nacar::scene
{
namespace
{
bool isNonNegative(float value)
{
  return std::isfinite(value) && value >= 0.0F;
}

template <typename Value>
std::optional<Value> valueOf(const ComponentTable<Value>& table,
                             std::uint32_t index)
{
  const auto* row = table.find(index);
  if (row == nullptr) {
    return std::nullopt;
  }
  return *row;
}
}

namespace
{
template <typename Value>
constexpr std::size_t rowBytes()
{
  return sizeof(Value) + 2U * sizeof(std::uint32_t);
}
}

Scene::Footprint Scene::footprint()
{
  return Footprint{.hotBytesPerNode =
                       sizeof(Node) + memory::SlotMap<Node>::overheadPerSlot(),
                   .fillRowBytes = rowBytes<Color>(),
                   .borderRowBytes = rowBytes<Border>(),
                   .cornersRowBytes = rowBytes<Corners>(),
                   .opacityRowBytes = rowBytes<float>(),
                   .resourceRowBytes = rowBytes<std::uint32_t>(),
                   .sparseIndexBytesPerSlot = sizeof(std::uint32_t)};
}

Result<Scene> Scene::create()
{
  auto scene = Scene{};
  scene.pending_.reserve(DAMAGE_LIST_CAPACITY);
  scene.damage_.reserve(DAMAGE_LIST_CAPACITY);
  scene.layout_ = std::make_unique<LayoutTree>();
  auto root = scene.addNode(Node{.kind = NodeKind::group});
  if (!root) {
    return tl::unexpected(root.error());
  }
  scene.root_ = *root;
  scene.nodeAt(root->slot.index)->layout = scene.layout_->createNode();
  scene.markLayout(root->slot.index);
  return scene;
}

NodeHandle Scene::root() const
{
  return root_;
}

Result<NodeHandle> Scene::createNode(NodeKind kind)
{
  auto created = addNode(Node{.kind = kind});
  if (!created) {
    return tl::unexpected(created.error());
  }
  nodeAt(created->slot.index)->layout = layout_->createNode();
  return created;
}

Result<void> Scene::setStyle(NodeHandle node, const Style& style)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  const auto styled = layout_->setStyle(nodeAt(*index)->layout, style);
  if (!styled) {
    return tl::unexpected(styled.error());
  }
  markLayout(*index);
  return {};
}

Result<void> Scene::setVisible(NodeHandle node, bool visible)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  if (nodeAt(*index)->visible != visible) {
    nodeAt(*index)->visible = visible;
    markPaintSubtree(*index);
  }
  return {};
}

Result<void> Scene::setHitTestable(NodeHandle node, bool hitTestable)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  nodeAt(*index)->hitTestable = hitTestable;
  return {};
}

Result<void> Scene::setClipsChildren(NodeHandle node, bool clipsChildren)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  if (nodeAt(*index)->clipsChildren != clipsChildren) {
    nodeAt(*index)->clipsChildren = clipsChildren;
    refreshSubtreeEdgesUp(*index);
    markPaintSubtree(*index);
  }
  return {};
}

Result<void> Scene::setFill(NodeHandle node, Color fill)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  fills_.assign(*index, fill);
  markPaint(*index);
  return {};
}

Result<void> Scene::setOpacity(NodeHandle node, float opacity)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  if (!std::isfinite(opacity) || opacity < 0.0F || opacity > 1.0F) {
    return fail(scene_errors::INVALID_VALUE);
  }
  opacities_.assign(*index, opacity);
  markPaintSubtree(*index);
  return {};
}

Result<void> Scene::setBorder(NodeHandle node, Border border)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  if (!isNonNegative(border.width)) {
    return fail(scene_errors::INVALID_VALUE);
  }
  borders_.assign(*index, border);
  markPaint(*index);
  return {};
}

Result<void> Scene::setCorners(NodeHandle node, Corners corners)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  const auto valid =
      isNonNegative(corners.topLeft) && isNonNegative(corners.topRight) &&
      isNonNegative(corners.bottomRight) && isNonNegative(corners.bottomLeft);
  if (!valid) {
    return fail(scene_errors::INVALID_VALUE);
  }
  corners_.assign(*index, corners);
  markPaint(*index);
  return {};
}

Result<void> Scene::setResource(NodeHandle node, std::uint32_t resource)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  const auto kind = nodeAt(*index)->kind;
  if (kind != NodeKind::text && kind != NodeKind::image) {
    return fail(scene_errors::WRONG_KIND);
  }
  const auto previous = valueOf(resources_, *index);
  retainResource(resource);
  resources_.assign(*index, resource);
  if (previous) {
    releaseResource(*previous);
  }
  if (nodeAt(*index)->measured) {
    const auto dirty = layout_->markDirty(nodeAt(*index)->layout);
    if (!dirty) {
      return tl::unexpected(dirty.error());
    }
    markLayout(*index);
  }
  markPaint(*index);
  return {};
}

void Scene::setResourceRelease(ResourceRelease release) noexcept
{
  resourceRelease_ = release;
}

void Scene::retainResource(std::uint32_t resource)
{
  ++resourceUsers_[resource];
}

void Scene::releaseResource(std::uint32_t resource)
{
  const auto users = resourceUsers_.find(resource);
  if (users == resourceUsers_.end() || --users->second != 0) {
    return;
  }
  resourceUsers_.erase(users);
  if (resourceRelease_.callback != nullptr) {
    resourceRelease_.callback(resourceRelease_.context, resource);
  }
}

Result<void> Scene::setMeasure(NodeHandle node, MeasureFunction measure)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  const auto kind = nodeAt(*index)->kind;
  if (kind != NodeKind::text && kind != NodeKind::image) {
    return fail(scene_errors::WRONG_KIND);
  }
  const auto measuring = layout_->setMeasure(nodeAt(*index)->layout, measure);
  if (!measuring) {
    return tl::unexpected(measuring.error());
  }
  measures_.assign(*index, measure);
  nodeAt(*index)->measured = true;
  markLayout(*index);
  return {};
}

Result<void> Scene::setPaintExtent(NodeHandle node, PaintExtent extent)
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  if (nodeAt(*index)->kind != NodeKind::text) {
    return fail(scene_errors::WRONG_KIND);
  }
  if (extent.callback == nullptr) {
    return fail(scene_errors::INVALID_EXTENT);
  }
  extents_.assign(*index, extent);
  markPaint(*index);
  return {};
}

Presentation Scene::presentationOf(std::uint32_t index) const
{
  const auto* node = nodeAt(index);
  auto presentation = Presentation{.shown = node->shown,
                                   .bounds = node->bounds,
                                   .clip = node->clipFrame()};
  if (const auto* ink = inks_.find(index); ink != nullptr) {
    presentation.ink = *ink;
  }
  return presentation;
}

Result<NodeInfo> Scene::info(NodeHandle node) const
{
  const auto index = indexOf(node);
  if (!index) {
    return tl::unexpected(index.error());
  }
  const auto* current = nodeAt(*index);
  const auto layout = layout_->nodeLayout(current->layout);
  if (!layout) {
    return tl::unexpected(layout.error());
  }
  return NodeInfo{.kind = current->kind,
                  .frame = layout->frame,
                  .bounds = current->bounds,
                  .visible = current->visible,
                  .hitTestable = current->hitTestable,
                  .clipsChildren = current->clipsChildren,
                  .parent = linkOf(current->parent),
                  .firstChild = linkOf(current->firstChild),
                  .lastChild = linkOf(current->lastChild),
                  .previousSibling = linkOf(current->previous),
                  .nextSibling = linkOf(current->next),
                  .childCount = current->childCount,
                  .fill = valueOf(fills_, *index),
                  .opacity = valueOf(opacities_, *index),
                  .border = valueOf(borders_, *index),
                  .corners = valueOf(corners_, *index),
                  .resource = valueOf(resources_, *index)};
}

bool Scene::hasNode(NodeHandle node) const
{
  return nodes_.find(node.slot) != nullptr;
}

std::size_t Scene::nodeCount() const
{
  return nodes_.size();
}

std::size_t Scene::layoutNodeCount() const
{
  return layout_->liveNodes();
}

ComponentRows Scene::componentRows() const
{
  return ComponentRows{.fills = fills_.size(),
                       .opacities = opacities_.size(),
                       .borders = borders_.size(),
                       .corners = corners_.size(),
                       .resources = resources_.size()};
}

UpdateCounters Scene::counters() const
{
  return counters_;
}

std::uint32_t Scene::rootIndex() const
{
  return root_.slot.index;
}

Result<std::uint32_t> Scene::indexOf(NodeHandle handle) const
{
  if (nodes_.find(handle.slot) == nullptr) {
    return fail(scene_errors::INVALID_NODE);
  }
  return handle.slot.index;
}

Result<NodeHandle> Scene::addNode(const Node& node)
{
  auto inserted = nodes_.insert(node);
  if (!inserted) {
    return tl::unexpected(inserted.error());
  }
  const auto index = inserted->index;
  if (index >= generations_.size()) {
    generations_.resize(static_cast<std::size_t>(index) + 1U, 0U);
  }
  generations_[index] = inserted->generation;
  return NodeHandle{.slot = *inserted};
}

NodeHandle Scene::handleOf(std::uint32_t index) const
{
  return NodeHandle{.slot =
                        memory::SlotHandle{.index = index,
                                           .generation = generations_[index]}};
}

std::optional<NodeHandle> Scene::linkOf(std::uint32_t index) const
{
  if (index == memory::NULL_INDEX) {
    return std::nullopt;
  }
  return handleOf(index);
}

Scene::Node* Scene::nodeAt(std::uint32_t index)
{
  if (index >= generations_.size()) {
    return nullptr;
  }
  return nodes_.find(
      memory::SlotHandle{.index = index, .generation = generations_[index]});
}

const Scene::Node* Scene::nodeAt(std::uint32_t index) const
{
  if (index >= generations_.size()) {
    return nullptr;
  }
  return nodes_.find(
      memory::SlotHandle{.index = index, .generation = generations_[index]});
}

bool Scene::isAttached(std::uint32_t index) const
{
  auto current = index;
  while (nodeAt(current)->parent != memory::NULL_INDEX) {
    current = nodeAt(current)->parent;
  }
  return current == rootIndex();
}

void Scene::markLayout(std::uint32_t index)
{
  if (!isAttached(index)) {
    return;
  }
  auto* node = nodeAt(index);
  if (!node->layoutDirty) {
    node->layoutDirty = true;
    layoutDirty_.push_back(index);
  }
}

void Scene::markLayoutSubtree(std::uint32_t index)
{
  if (!isAttached(index)) {
    return;
  }
  for (auto node = index; node != memory::NULL_INDEX;
       node = following(index, node)) {
    markLayout(node);
  }
}

void Scene::markPaint(std::uint32_t index)
{
  auto* node = nodeAt(index);
  if (!node->paintDirty) {
    node->paintDirty = true;
    paintDirty_.push_back(index);
  }
  markDisplay(index);
}

void Scene::markPaintSubtree(std::uint32_t index)
{
  for (auto node = index; node != memory::NULL_INDEX;
       node = following(index, node)) {
    markPaint(node);
  }
}

void Scene::markDisplay(std::uint32_t index)
{
  auto* node = nodeAt(index);
  if (!node->displayDirty) {
    node->displayDirty = true;
    displayDirty_.push_back(handleOf(index));
  }
}

void Scene::markDisplaySubtree(std::uint32_t index)
{
  for (auto node = index; node != memory::NULL_INDEX;
       node = following(index, node)) {
    markDisplay(node);
  }
}

void Scene::takeDisplayChanges(const void* consumer, DisplayChanges& changes)
{
  changes.nodes.clear();
  changes.nodes.swap(displayDirty_);
  for (const auto handle : changes.nodes) {
    if (auto* node = nodes_.find(handle.slot); node != nullptr) {
      node->displayDirty = false;
    }
  }
  changes.shape = displayShape_;
  changes.resync = consumer != displayConsumer_;
  displayShape_ = false;
  displayConsumer_ = consumer;
}
}
