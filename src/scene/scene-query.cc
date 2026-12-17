#include "base/memory/slot-map.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <cstdint>
#include <optional>

namespace nacar::scene
{
std::optional<NodeHandle> Scene::hitTest(Point point) const
{
  const auto top = rootIndex();
  const auto* node = nodeAt(top);
  if (!node->visible || !contains(node->subtree, point)) {
    return std::nullopt;
  }
  auto index = top;
  auto entering = true;
  while (true) {
    if (entering) {
      entering = false;
      if (node->firstChild != memory::NULL_INDEX) {
        const auto childClip = childClipOf(*node);
        if (!childClip.has_value() || contains(*childClip, point)) {
          auto child = node->lastChild;
          if (const auto* candidate = candidateFrom(child, point)) {
            index = child;
            node = candidate;
            entering = true;
            continue;
          }
        }
      }
    }
    if (node->hitTestable &&
        contains(clipped(node->bounds, node->clipFrame()), point)) {
      return handleOf(index);
    }
    auto sibling = node->previous;
    if (const auto* candidate = candidateFrom(sibling, point)) {
      index = sibling;
      node = candidate;
      entering = true;
    }
    else if (index == top) {
      return std::nullopt;
    }
    else {
      index = node->parent;
      node = nodeAt(index);
    }
  }
}

const Scene::Node* Scene::candidateFrom(std::uint32_t& index, Point point) const
{
  auto current = index;
  while (current != memory::NULL_INDEX) {
    const auto* node = nodeAt(current);
    if (node->visible && contains(node->subtree, point)) {
      index = current;
      return node;
    }
    current = node->previous;
  }
  index = memory::NULL_INDEX;
  return nullptr;
}
}
