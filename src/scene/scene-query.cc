#include "base/memory/slot-map.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <optional>

namespace nacar::scene
{
std::optional<NodeHandle> Scene::hitTest(Point point) const
{
  const auto top = rootIndex();
  auto candidate = memory::NULL_INDEX;
  auto index = top;
  while (index != memory::NULL_INDEX) {
    const auto* node = nodeAt(index);
    if (!node->visible) {
      index = afterSubtree(top, index);
      continue;
    }
    if (node->hitTestable &&
        contains(clipped(node->bounds, node->clip), point)) {
      candidate = index;
    }
    const auto childClip = childClipOf(*node);
    const auto reachable =
        !childClip.has_value() || contains(*childClip, point);
    index = reachable ? following(top, index) : afterSubtree(top, index);
  }
  if (candidate == memory::NULL_INDEX) {
    return std::nullopt;
  }
  return handleOf(candidate);
}
}
