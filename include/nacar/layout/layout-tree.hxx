#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/measure.hxx>
#include <nacar/layout/style.hxx>
#include <optional>

namespace nacar
{
struct NodeId
{
  std::uint32_t slot = 0;
  std::uint32_t generation = 0;

  friend bool operator==(const NodeId&, const NodeId&) = default;
};

struct Frame
{
  float x = 0.0F;
  float y = 0.0F;
  float width = 0.0F;
  float height = 0.0F;
};

struct Insets
{
  float left = 0.0F;
  float top = 0.0F;
  float right = 0.0F;
  float bottom = 0.0F;
};

struct NodeLayout
{
  Frame frame{};
  Insets padding{};
  Insets border{};
  bool changed = false;
};

struct ChildPlacement
{
  NodeId parent{};
  NodeId child{};
  std::size_t index = 0;
};

struct ComputeOptions
{
  NodeId root{};
  std::optional<float> availableWidth = std::nullopt;
  std::optional<float> availableHeight = std::nullopt;
  Direction direction = Direction::ltr;
  float pointScale = 1.0F;
};

class LayoutTree final
{
public:
  LayoutTree();
  LayoutTree(const LayoutTree&) = delete;
  LayoutTree& operator=(const LayoutTree&) = delete;
  LayoutTree(LayoutTree&&) = delete;
  LayoutTree& operator=(LayoutTree&&) = delete;
  ~LayoutTree();

  NodeId createNode();
  Result<void> insertChild(const ChildPlacement& placement);
  Result<void> removeChild(NodeId parent, NodeId child);
  Result<void> setStyle(NodeId node, const Style& style);
  Result<Style> style(NodeId node) const;
  Result<void> setMeasure(NodeId node, MeasureFunction measure);
  Result<void> markDirty(NodeId node);
  Result<bool> isDirty(NodeId node) const;
  Result<void> compute(const ComputeOptions& options);
  Result<NodeLayout> nodeLayout(NodeId node) const;
  std::size_t liveNodes() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}
