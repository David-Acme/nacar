#include "layout/input-check.hxx"
#include "layout/yoga-style.hxx"

#include <array>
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

static_assert(YGMeasureModeUndefined == 0 && YGMeasureModeExactly == 1 &&
              YGMeasureModeAtMost == 2);

inline constexpr auto MEASURE_MODES = std::to_array<MeasureMode>(
    {MeasureMode::undefined, MeasureMode::exactly, MeasureMode::atMost});

Constraint constraintOf(YGMeasureMode mode, float points)
{
  const auto measured = MEASURE_MODES.at(static_cast<std::size_t>(mode));
  if (measured == MeasureMode::undefined) {
    return Constraint{};
  }
  return Constraint{.mode = measured, .points = points};
}

bool isValidSize(Size size)
{
  return std::isfinite(size.width) && std::isfinite(size.height) &&
         size.width >= 0.0F && size.height >= 0.0F;
}
}

struct LayoutTree::Impl
{
  struct Slot
  {
    YGNodeRef yoga = nullptr;
    MeasureFunction measure{};
    std::uint32_t generation = 1;
    layout_detail::GapUnits gapUnits{};
    bool invalidMeasure = false;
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
      if (slot.yoga != nullptr && YGNodeGetParent(slot.yoga) == nullptr) {
        roots.push_back(slot.yoga);
      }
    }
    for (const auto root : roots) {
      YGNodeFreeRecursive(root);
    }
    YGConfigFree(config);
  }

  static Slot* slotOf(YGNodeConstRef node)
  {
    return static_cast<Slot*>(YGNodeGetContext(node));
  }

  static YGSize measureNode(YGNodeConstRef node, float width,
                            YGMeasureMode widthMode, float height,
                            YGMeasureMode heightMode)
  {
    auto* slot = slotOf(node);
    const auto request =
        MeasureRequest{.width = constraintOf(widthMode, width),
                       .height = constraintOf(heightMode, height),
                       .key = slot->measure.key};
    const auto size = slot->measure.callback(slot->measure.context, request);
    if (!isValidSize(size)) {
      slot->invalidMeasure = true;
      return YGSize{.width = 0.0F, .height = 0.0F};
    }
    return YGSize{.width = size.width, .height = size.height};
  }

  Slot* find(NodeId id)
  {
    if (id.slot >= slots.size()) {
      return nullptr;
    }
    auto& slot = slots[id.slot];
    if (slot.yoga == nullptr || slot.generation != id.generation) {
      return nullptr;
    }
    return &slot;
  }

  void relink()
  {
    for (auto& slot : slots) {
      if (slot.yoga != nullptr) {
        YGNodeSetContext(slot.yoga, &slot);
      }
    }
  }

  NodeId createNode()
  {
    auto index = std::uint32_t{0};
    if (freeSlots.empty()) {
      const auto capacity = slots.capacity();
      slots.emplace_back();
      index = static_cast<std::uint32_t>(slots.size() - 1);
      if (slots.capacity() != capacity) {
        relink();
      }
    }
    else {
      index = freeSlots.back();
      freeSlots.pop_back();
    }
    auto& slot = slots[index];
    slot.yoga = YGNodeNewWithConfig(config);
    layout_detail::applyStyle(slot.yoga, Style{});
    YGNodeSetContext(slot.yoga, &slot);
    live += 1;
    return NodeId{.slot = index, .generation = slot.generation};
  }

  void release(Slot& slot)
  {
    const auto index = static_cast<std::uint32_t>(&slot - slots.data());
    slot = Slot{.generation = slot.generation + 1U};
    freeSlots.push_back(index);
    live -= 1;
  }

  std::vector<Slot*> subtree(YGNodeRef root) const
  {
    auto nodes = std::vector<Slot*>{};
    auto pending = std::vector<YGNodeRef>{root};
    while (!pending.empty()) {
      const auto node = pending.back();
      pending.pop_back();
      nodes.push_back(slotOf(node));
      for (auto index = std::size_t{0}; index < YGNodeGetChildCount(node);
           ++index) {
        pending.push_back(YGNodeGetChild(node, index));
      }
    }
    return nodes;
  }

  void destroy(Slot& root)
  {
    const auto yoga = root.yoga;
    const auto nodes = subtree(yoga);
    YGNodeFreeRecursive(yoga);
    for (auto* node : nodes) {
      release(*node);
    }
  }

  Result<void> insertChild(const ChildPlacement& placement)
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
    const auto* parentSlot = find(parent);
    auto* childSlot = find(child);
    if (parentSlot == nullptr || childSlot == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    if (YGNodeGetParent(childSlot->yoga) != parentSlot->yoga) {
      return fail(layout_errors::NOT_CHILD);
    }
    YGNodeRemoveChild(parentSlot->yoga, childSlot->yoga);
    destroy(*childSlot);
    return {};
  }

  Result<void> setStyle(NodeId id, const Style& style)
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
    node->gapUnits = layout_detail::gapUnitsOf(style);
    return {};
  }

  Result<Style> styleOf(NodeId id)
  {
    const auto* node = find(id);
    if (node == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    return layout_detail::readStyle(node->yoga, node->gapUnits);
  }

  Result<void> setMeasure(NodeId id, MeasureFunction measure)
  {
    auto* node = find(id);
    if (node == nullptr) {
      return fail(layout_errors::INVALID_NODE);
    }
    if (measure.callback == nullptr) {
      return fail(layout_errors::INVALID_MEASURE,
                  "the measure function is empty");
    }
    if (YGNodeGetChildCount(node->yoga) > 0) {
      return fail(layout_errors::MEASURED_HAS_CHILDREN);
    }
    node->measure = measure;
    YGNodeSetMeasureFunc(node->yoga, &measureNode);
    YGNodeMarkDirty(node->yoga);
    return {};
  }

  Result<void> markNodeDirty(NodeId id)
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

  Result<bool> isDirty(NodeId id)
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
      if (slot.yoga != nullptr) {
        YGNodeSetConfig(slot.yoga, next);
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
    for (auto& slot : slots) {
      if (slot.yoga != nullptr) {
        YGNodeSetHasNewLayout(slot.yoga, false);
      }
      slot.invalidMeasure = false;
    }
    YGNodeCalculateLayout(root->yoga,
                          options.availableWidth.value_or(UNDEFINED_VALUE),
                          options.availableHeight.value_or(UNDEFINED_VALUE),
                          layout_detail::yogaDirection(options.direction));
    auto invalid = false;
    for (const auto& slot : slots) {
      if (slot.invalidMeasure) {
        YGNodeMarkDirty(slot.yoga);
        invalid = true;
      }
    }
    if (invalid) {
      return fail(layout_errors::INVALID_MEASURE,
                  "a measure function returned a negative or non-finite size");
    }
    return {};
  }

  Result<NodeLayout> nodeLayout(NodeId id)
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
  return impl_->setMeasure(node, measure);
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
