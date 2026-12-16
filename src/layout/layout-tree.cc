#include "layout/input-check.hxx"
#include "layout/yoga-style.hxx"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-errors.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/measure.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <utility>
#include <vector>
#include <yoga/YGConfig.h>
#include <yoga/YGEnums.h>
#include <yoga/YGNode.h>
#include <yoga/YGNodeLayout.h>

namespace nacar
{
namespace
{
constexpr auto UNDEFINED_VALUE = std::numeric_limits<float>::quiet_NaN();

Constraint constraintOf(YGMeasureMode mode, float points)
{
  switch (mode) {
    case YGMeasureModeExactly:
      return Constraint{.mode = MeasureMode::exactly, .points = points};
    case YGMeasureModeAtMost:
      return Constraint{.mode = MeasureMode::atMost, .points = points};
    case YGMeasureModeUndefined:
      return Constraint{};
  }
  return Constraint{};
}

bool isValidSize(Size size)
{
  return std::isfinite(size.width) && std::isfinite(size.height) &&
         size.width >= 0.0F && size.height >= 0.0F;
}
}

struct LayoutTree::Impl
{
  struct Record
  {
    NodeId id{};
    YGNodeRef yoga = nullptr;
    Style style{};
    MeasureFunction measure;
    Impl* owner = nullptr;
  };

  struct Slot
  {
    std::uint32_t generation = 1;
    std::unique_ptr<Record> record;
  };

  Impl() : config{YGConfigNew()} {}

  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  Impl(Impl&&) = delete;
  Impl& operator=(Impl&&) = delete;

  ~Impl()
  {
    auto roots = std::vector<YGNodeRef>{};
    for (const auto& slot : slots) {
      if (slot.record && YGNodeGetParent(slot.record->yoga) == nullptr) {
        roots.push_back(slot.record->yoga);
      }
    }
    for (const auto root : roots) {
      YGNodeFreeRecursive(root);
    }
    YGConfigFree(config);
  }

  static Record* recordOf(YGNodeConstRef node)
  {
    return static_cast<Record*>(YGNodeGetContext(node));
  }

  static YGSize measureNode(YGNodeConstRef node, float width,
                            YGMeasureMode widthMode, float height,
                            YGMeasureMode heightMode)
  {
    const auto* record = recordOf(node);
    const auto size = record->measure(
        MeasureRequest{.width = constraintOf(widthMode, width),
                       .height = constraintOf(heightMode, height)});
    if (!isValidSize(size)) {
      record->owner->invalidMeasure = true;
      return YGSize{.width = 0.0F, .height = 0.0F};
    }
    return YGSize{.width = size.width, .height = size.height};
  }

  Record* find(NodeId id) const
  {
    if (id.slot >= slots.size()) {
      return nullptr;
    }
    const auto& slot = slots[id.slot];
    if (!slot.record || slot.generation != id.generation) {
      return nullptr;
    }
    return slot.record.get();
  }

  NodeId createNode()
  {
    auto index = std::uint32_t{0};
    if (freeSlots.empty()) {
      index = static_cast<std::uint32_t>(slots.size());
      slots.emplace_back();
    }
    else {
      index = freeSlots.back();
      freeSlots.pop_back();
    }
    auto& slot = slots[index];
    auto record = std::make_unique<Record>();
    record->id = NodeId{.slot = index, .generation = slot.generation};
    record->yoga = YGNodeNewWithConfig(config);
    record->owner = this;
    YGNodeSetContext(record->yoga, record.get());
    slot.record = std::move(record);
    live += 1;
    return slot.record->id;
  }

  void release(NodeId id)
  {
    auto& slot = slots[id.slot];
    slot.record.reset();
    slot.generation += 1;
    freeSlots.push_back(id.slot);
    live -= 1;
  }

  std::vector<NodeId> subtree(YGNodeRef root) const
  {
    auto ids = std::vector<NodeId>{};
    auto pending = std::vector<YGNodeRef>{root};
    while (!pending.empty()) {
      const auto node = pending.back();
      pending.pop_back();
      ids.push_back(recordOf(node)->id);
      for (auto index = std::size_t{0}; index < YGNodeGetChildCount(node);
           ++index) {
        pending.push_back(YGNodeGetChild(node, index));
      }
    }
    return ids;
  }

  void destroy(NodeId root)
  {
    const auto yoga = find(root)->yoga;
    const auto ids = subtree(yoga);
    YGNodeFreeRecursive(yoga);
    for (const auto id : ids) {
      release(id);
    }
  }

  Result<void> insertChild(const ChildPlacement& placement) const
  {
    const auto* parent = find(placement.parent);
    const auto* child = find(placement.child);
    if (parent == nullptr || child == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    if (YGNodeGetParent(child->yoga) != nullptr) {
      return fail(layout_errors::ALREADY_ATTACHED);
    }
    if (YGNodeHasMeasureFunc(parent->yoga)) {
      return fail(layout_errors::MEASURED_HAS_CHILDREN);
    }
    if (placement.index > YGNodeGetChildCount(parent->yoga)) {
      return fail(layout_errors::INDEX_OUT_OF_RANGE);
    }
    for (auto node = parent->yoga; node != nullptr;
         node = YGNodeGetParent(node)) {
      if (node == child->yoga) {
        return fail(layout_errors::CYCLE);
      }
    }
    YGNodeInsertChild(parent->yoga, child->yoga, placement.index);
    return {};
  }

  Result<void> removeChild(NodeId parent, NodeId child)
  {
    const auto* parentRecord = find(parent);
    const auto* childRecord = find(child);
    if (parentRecord == nullptr || childRecord == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    if (YGNodeGetParent(childRecord->yoga) != parentRecord->yoga) {
      return fail(layout_errors::NOT_CHILD);
    }
    YGNodeRemoveChild(parentRecord->yoga, childRecord->yoga);
    destroy(child);
    return {};
  }

  Result<void> setStyle(NodeId id, const Style& style) const
  {
    auto* node = find(id);
    if (node == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    auto checked = layout_detail::checkStyle(style);
    if (!checked) {
      return checked;
    }
    layout_detail::applyStyle(node->yoga, style);
    node->style = style;
    return {};
  }

  Result<Style> styleOf(NodeId id) const
  {
    const auto* node = find(id);
    if (node == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    return node->style;
  }

  Result<void> setMeasure(NodeId id, MeasureFunction measure) const
  {
    auto* node = find(id);
    if (node == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    if (!measure) {
      return fail(layout_errors::INVALID_MEASURE,
                  "the measure function is empty");
    }
    if (YGNodeGetChildCount(node->yoga) > 0) {
      return fail(layout_errors::MEASURED_HAS_CHILDREN);
    }
    node->measure = std::move(measure);
    YGNodeSetMeasureFunc(node->yoga, &measureNode);
    YGNodeMarkDirty(node->yoga);
    return {};
  }

  Result<void> markNodeDirty(NodeId id) const
  {
    const auto* node = find(id);
    if (node == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    if (!YGNodeHasMeasureFunc(node->yoga)) {
      return fail(layout_errors::NOT_MEASURED);
    }
    YGNodeMarkDirty(node->yoga);
    return {};
  }

  Result<bool> isDirty(NodeId id) const
  {
    const auto* node = find(id);
    if (node == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    return YGNodeIsDirty(node->yoga);
  }

  void rescale(float scale)
  {
    const auto next = YGConfigNew();
    YGConfigSetPointScaleFactor(next, scale);
    for (const auto& slot : slots) {
      if (slot.record) {
        YGNodeSetConfig(slot.record->yoga, next);
      }
    }
    YGConfigFree(config);
    config = next;
    pointScale = scale;
  }

  Result<void> compute(const ComputeOptions& options)
  {
    auto checked = layout_detail::checkOptions(options);
    if (!checked) {
      return checked;
    }
    const auto* root = find(options.root);
    if (root == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    if (YGNodeGetParent(root->yoga) != nullptr) {
      return fail(layout_errors::NOT_ROOT);
    }
    if (options.pointScale != pointScale) {
      rescale(options.pointScale);
    }
    for (const auto& slot : slots) {
      if (slot.record) {
        YGNodeSetHasNewLayout(slot.record->yoga, false);
      }
    }
    invalidMeasure = false;
    YGNodeCalculateLayout(root->yoga,
                          options.availableWidth.value_or(UNDEFINED_VALUE),
                          options.availableHeight.value_or(UNDEFINED_VALUE),
                          layout_detail::yogaDirection(options.direction));
    if (invalidMeasure) {
      return fail(layout_errors::INVALID_MEASURE,
                  "a measure function returned a negative or non-finite size");
    }
    return {};
  }

  Result<NodeLayout> nodeLayout(NodeId id) const
  {
    const auto* node = find(id);
    if (node == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    const auto yoga = node->yoga;
    return NodeLayout{
        .frame = Frame{.x = YGNodeLayoutGetLeft(yoga),
                       .y = YGNodeLayoutGetTop(yoga),
                       .width = YGNodeLayoutGetWidth(yoga),
                       .height = YGNodeLayoutGetHeight(yoga)},
        .padding = Insets{.left = YGNodeLayoutGetPadding(yoga, YGEdgeLeft),
                          .top = YGNodeLayoutGetPadding(yoga, YGEdgeTop),
                          .right = YGNodeLayoutGetPadding(yoga, YGEdgeRight),
                          .bottom = YGNodeLayoutGetPadding(yoga, YGEdgeBottom)},
        .border = Insets{.left = YGNodeLayoutGetBorder(yoga, YGEdgeLeft),
                         .top = YGNodeLayoutGetBorder(yoga, YGEdgeTop),
                         .right = YGNodeLayoutGetBorder(yoga, YGEdgeRight),
                         .bottom = YGNodeLayoutGetBorder(yoga, YGEdgeBottom)},
        .changed = YGNodeGetHasNewLayout(yoga)};
  }

  YGConfigRef config = nullptr;
  float pointScale = 1.0F;
  std::vector<Slot> slots;
  std::vector<std::uint32_t> freeSlots;
  std::size_t live = 0;
  bool invalidMeasure = false;
};

LayoutTree::LayoutTree() : impl_{std::make_unique<Impl>()} {}

LayoutTree::~LayoutTree() = default;

NodeId LayoutTree::createNode()
{
  return impl_->createNode();
}

Result<void> LayoutTree::insertChild(const ChildPlacement& placement)
{
  return impl_->insertChild(placement);
}

Result<void> LayoutTree::removeChild(NodeId parent, NodeId child)
{
  return impl_->removeChild(parent, child);
}

Result<void> LayoutTree::setStyle(NodeId node, const Style& style)
{
  return impl_->setStyle(node, style);
}

Result<Style> LayoutTree::style(NodeId node) const
{
  return impl_->styleOf(node);
}

Result<void> LayoutTree::setMeasure(NodeId node, MeasureFunction measure)
{
  return impl_->setMeasure(node, std::move(measure));
}

Result<void> LayoutTree::markDirty(NodeId node)
{
  return impl_->markNodeDirty(node);
}

Result<bool> LayoutTree::isDirty(NodeId node) const
{
  return impl_->isDirty(node);
}

Result<void> LayoutTree::compute(const ComputeOptions& options)
{
  return impl_->compute(options);
}

Result<NodeLayout> LayoutTree::nodeLayout(NodeId node) const
{
  return impl_->nodeLayout(node);
}

std::size_t LayoutTree::liveNodes() const
{
  return impl_->live;
}
}
