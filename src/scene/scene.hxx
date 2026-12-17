#pragma once

#include "base/memory/slot-map.hxx"
#include "scene/component-table.hxx"
#include "scene/geometry.hxx"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <span>
#include <vector>

namespace nacar::scene
{
inline constexpr std::size_t NODE_BYTE_BUDGET = 96;

enum class NodeKind : std::uint8_t
{
  group,
  rect,
  text,
  image
};

struct NodeHandle
{
  memory::SlotHandle slot{};

  friend bool operator==(const NodeHandle&, const NodeHandle&) = default;
};

struct Color
{
  std::uint8_t red = 0;
  std::uint8_t green = 0;
  std::uint8_t blue = 0;
  std::uint8_t alpha = 0;

  friend bool operator==(const Color&, const Color&) = default;
};

struct Border
{
  float width = 0.0F;
  Color colour{};

  friend bool operator==(const Border&, const Border&) = default;
};

struct Corners
{
  float topLeft = 0.0F;
  float topRight = 0.0F;
  float bottomRight = 0.0F;
  float bottomLeft = 0.0F;

  friend bool operator==(const Corners&, const Corners&) = default;
};

struct Viewport
{
  float width = 0.0F;
  float height = 0.0F;
};

struct NodeInfo
{
  NodeKind kind = NodeKind::group;
  Frame frame{};
  Frame bounds{};
  bool visible = true;
  bool hitTestable = true;
  bool clipsChildren = false;
  std::optional<NodeHandle> parent;
  std::optional<NodeHandle> firstChild;
  std::optional<NodeHandle> lastChild;
  std::optional<NodeHandle> previousSibling;
  std::optional<NodeHandle> nextSibling;
  std::size_t childCount = 0;
  std::optional<Color> fill;
  std::optional<float> opacity;
  std::optional<Border> border;
  std::optional<Corners> corners;
  std::optional<std::uint32_t> resource;
};

struct PaintExtentRequest
{
  std::uint32_t key = 0;
  Frame bounds{};
};

using PaintExtentCallback =
    Result<Frame> (*)(void* context, const PaintExtentRequest& request);

struct PaintExtent
{
  PaintExtentCallback callback = nullptr;
  void* context = nullptr;
  std::uint32_t key = 0;
};

using ResourceReleaseCallback = void (*)(void* context, std::uint32_t resource);

struct ResourceRelease
{
  ResourceReleaseCallback callback = nullptr;
  void* context = nullptr;
};

struct UpdateCounters
{
  std::size_t layoutPasses = 0;
  std::size_t nodesVisited = 0;
};

struct ComponentRows
{
  std::size_t fills = 0;
  std::size_t opacities = 0;
  std::size_t borders = 0;
  std::size_t corners = 0;
  std::size_t resources = 0;
};

struct DisplayChanges
{
  std::vector<NodeHandle> nodes;
  bool shape = false;
  bool resync = true;
};

class Scene final
{
public:
  struct Footprint
  {
    std::size_t hotBytesPerNode = 0;
    std::size_t fillRowBytes = 0;
    std::size_t borderRowBytes = 0;
    std::size_t cornersRowBytes = 0;
    std::size_t opacityRowBytes = 0;
    std::size_t resourceRowBytes = 0;
    std::size_t sparseIndexBytesPerSlot = 0;
  };

  static Result<Scene> create();
  static Footprint footprint();

  Scene(const Scene&) = delete;
  Scene& operator=(const Scene&) = delete;
  Scene(Scene&&) noexcept = default;
  Scene& operator=(Scene&&) noexcept = default;
  ~Scene() = default;

  NodeHandle root() const;
  Result<NodeHandle> createNode(NodeKind kind);
  Result<void> appendChild(NodeHandle parent, NodeHandle child);
  Result<void> insertBefore(NodeHandle sibling, NodeHandle child);
  Result<void> reparent(NodeHandle child, NodeHandle parent);
  Result<void> removeSubtree(NodeHandle node);

  Result<void> setStyle(NodeHandle node, const Style& style);
  Result<void> setVisible(NodeHandle node, bool visible);
  Result<void> setHitTestable(NodeHandle node, bool hitTestable);
  Result<void> setClipsChildren(NodeHandle node, bool clipsChildren);
  Result<void> setFill(NodeHandle node, Color fill);
  Result<void> setOpacity(NodeHandle node, float opacity);
  Result<void> setBorder(NodeHandle node, Border border);
  Result<void> setCorners(NodeHandle node, Corners corners);
  Result<void> setResource(NodeHandle node, std::uint32_t resource);
  Result<void> setMeasure(NodeHandle node, MeasureFunction measure);
  Result<void> setPaintExtent(NodeHandle node, PaintExtent extent);
  void setResourceRelease(ResourceRelease release) noexcept;

  Result<NodeInfo> info(NodeHandle node) const;
  Result<std::span<const Frame>> update(const Viewport& viewport);
  std::optional<NodeHandle> hitTest(Point point) const;

  template <typename Visitor>
  void forEachInPaintOrder(Visitor visit) const;

  std::size_t nodeCount() const;
  std::size_t layoutNodeCount() const;
  ComponentRows componentRows() const;
  UpdateCounters counters() const;
  bool hasNode(NodeHandle node) const;
  void takeDisplayChanges(const void* consumer, DisplayChanges& changes);

private:
  struct Node
  {
    std::uint32_t parent = memory::NULL_INDEX;
    std::uint32_t firstChild = memory::NULL_INDEX;
    std::uint32_t lastChild = memory::NULL_INDEX;
    std::uint32_t previous = memory::NULL_INDEX;
    std::uint32_t next = memory::NULL_INDEX;
    std::uint32_t childCount = 0;
    NodeId layout{};
    Frame bounds{};
    Frame clip{};
    Edges subtree = EMPTY_EDGES;
    NodeKind kind = NodeKind::group;
    bool visible : 1 = true;
    bool hitTestable : 1 = true;
    bool clipsChildren : 1 = false;
    bool paintDirty : 1 = false;
    bool layoutDirty : 1 = false;
    bool shown : 1 = false;
    bool hasClip : 1 = false;
    bool edgesDirty : 1 = false;
    bool displayDirty : 1 = false;
    bool measured : 1 = false;

    std::optional<Frame> clipFrame() const
    {
      if (!hasClip) {
        return std::nullopt;
      }
      return clip;
    }

    void setClipFrame(const std::optional<Frame>& value)
    {
      hasClip = value.has_value();
      clip = value.value_or(Frame{});
    }
  };

  static_assert(sizeof(Node) + memory::SlotMap<Node>::overheadPerSlot() <=
                    NODE_BYTE_BUDGET,
                "a scene node exceeds its byte budget");

  struct Attachment
  {
    std::uint32_t parent = memory::NULL_INDEX;
    std::uint32_t child = memory::NULL_INDEX;
    std::uint32_t before = memory::NULL_INDEX;
    std::uint32_t position = 0;
  };

  Scene() = default;

  std::uint32_t rootIndex() const;
  Result<std::uint32_t> indexOf(NodeHandle handle) const;
  Result<NodeHandle> addNode(const Node& node);
  NodeHandle handleOf(std::uint32_t index) const;
  std::optional<NodeHandle> linkOf(std::uint32_t index) const;
  bool isAttached(std::uint32_t index) const;
  Node* nodeAt(std::uint32_t index);
  const Node* nodeAt(std::uint32_t index) const;
  std::uint32_t following(std::uint32_t top, std::uint32_t index) const;
  std::uint32_t afterSubtree(std::uint32_t top, std::uint32_t index) const;
  static std::optional<Frame> childClipOf(const Node& node);

  Presentation presentationOf(std::uint32_t index) const;
  Result<void> refreshInk(std::uint32_t index, bool stale);

  void markLayout(std::uint32_t index);
  void markLayoutSubtree(std::uint32_t index);
  void markPaint(std::uint32_t index);
  void markPaintSubtree(std::uint32_t index);
  void markDisplay(std::uint32_t index);
  void markDisplaySubtree(std::uint32_t index);

  void collectSubtree(std::uint32_t index,
                      std::vector<std::uint32_t>& order) const;
  std::uint32_t deepestLast(std::uint32_t index) const;
  std::uint32_t predecessor(std::uint32_t top, std::uint32_t index) const;
  Edges reachOf(const Node& node) const;
  Edges subtreeEdgesOf(std::uint32_t index) const;
  void refreshSubtreeEdges(std::uint32_t top);
  void refreshSubtreeEdgesUp(std::uint32_t index);
  void growSubtreeEdgesUp(std::uint32_t index, Edges added);
  void markEdgesDirty(std::uint32_t index);
  std::uint32_t firstMarkedFrom(std::uint32_t index) const;
  void refreshMarkedEdges();
  const Node* candidateFrom(std::uint32_t& index, Point point) const;
  bool isAncestorOrSelf(std::uint32_t ancestor, std::uint32_t index) const;
  std::uint32_t positionOf(std::uint32_t parent, std::uint32_t sibling) const;
  void linkLast(std::uint32_t parent, std::uint32_t child);
  void linkBefore(const Attachment& attachment);
  void unlink(std::uint32_t index);
  Result<void> attach(const Attachment& attachment);
  Result<void> moveSubtree(std::uint32_t child, std::uint32_t parent);

  Result<void> refreshNode(std::uint32_t index);
  Result<void> refreshPaintDirty();

  memory::SlotMap<Node> nodes_;
  std::vector<std::uint32_t> generations_;
  std::unique_ptr<LayoutTree> layout_;
  NodeHandle root_;
  ComponentTable<Color> fills_;
  ComponentTable<float> opacities_;
  ComponentTable<Border> borders_;
  ComponentTable<Corners> corners_;
  void retainResource(std::uint32_t resource);
  void releaseResource(std::uint32_t resource);
  ResourceRelease resourceRelease_{};
  std::map<std::uint32_t, std::uint32_t> resourceUsers_;
  ComponentTable<std::uint32_t> resources_;
  ComponentTable<MeasureFunction> measures_;
  ComponentTable<PaintExtent> extents_;
  ComponentTable<Frame> inks_;
  std::vector<std::uint32_t> layoutDirty_;
  std::vector<std::uint32_t> paintDirty_;
  std::vector<Frame> pending_;
  bool edgesPending_ = false;
  std::vector<Frame> damage_;
  std::vector<NodeHandle> displayDirty_;
  bool displayShape_ = false;
  const void* displayConsumer_ = nullptr;
  Viewport viewport_{};
  UpdateCounters counters_{};

  friend struct SceneTestAccess;
};

template <typename Visitor>
void Scene::forEachInPaintOrder(Visitor visit) const
{
  const auto top = rootIndex();
  auto index = top;
  while (index != memory::NULL_INDEX) {
    const auto* node = nodeAt(index);
    if (node->visible) {
      visit(handleOf(index), node->kind, node->bounds, node->clipFrame());
      index = following(top, index);
    }
    else {
      index = afterSubtree(top, index);
    }
  }
}
}
