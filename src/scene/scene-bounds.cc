#include "base/memory/slot-map.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <cstdint>
#include <optional>

namespace nacar::scene
{
std::uint32_t Scene::deepestLast(std::uint32_t index) const
{
  auto current = index;
  while (nodeAt(current)->lastChild != memory::NULL_INDEX) {
    current = nodeAt(current)->lastChild;
  }
  return current;
}

std::uint32_t Scene::predecessor(std::uint32_t top, std::uint32_t index) const
{
  if (index == top) {
    return memory::NULL_INDEX;
  }
  const auto* node = nodeAt(index);
  if (node->previous != memory::NULL_INDEX) {
    return deepestLast(node->previous);
  }
  return node->parent;
}

Edges Scene::reachOf(const Node& node) const
{
  const auto childClip = childClipOf(node);
  return childClip.has_value() ? edgesOf(*childClip) : UNBOUNDED_EDGES;
}

Edges Scene::subtreeEdgesOf(std::uint32_t index) const
{
  const auto* node = nodeAt(index);
  auto below = EMPTY_EDGES;
  for (auto child = node->firstChild; child != memory::NULL_INDEX;
       child = nodeAt(child)->next) {
    below = unite(below, nodeAt(child)->subtree);
  }
  const auto own = edgesOf(clipped(node->bounds, node->clipFrame()));
  return unite(own, intersect(below, reachOf(*node)));
}

void Scene::refreshSubtreeEdges(std::uint32_t top)
{
  for (auto index = deepestLast(top); index != memory::NULL_INDEX;
       index = predecessor(top, index)) {
    nodeAt(index)->subtree = subtreeEdgesOf(index);
  }
}

void Scene::refreshSubtreeEdgesUp(std::uint32_t index)
{
  for (auto current = index; current != memory::NULL_INDEX;
       current = nodeAt(current)->parent) {
    const auto edges = subtreeEdgesOf(current);
    auto* node = nodeAt(current);
    if (node->subtree == edges) {
      break;
    }
    node->subtree = edges;
  }
}

void Scene::markEdgesDirty(std::uint32_t index)
{
  edgesPending_ = true;
  for (auto current = index;
       current != memory::NULL_INDEX && !nodeAt(current)->edgesDirty;
       current = nodeAt(current)->parent) {
    nodeAt(current)->edgesDirty = true;
  }
}

std::uint32_t Scene::firstMarkedFrom(std::uint32_t index) const
{
  for (auto current = index; current != memory::NULL_INDEX;
       current = nodeAt(current)->next) {
    if (nodeAt(current)->edgesDirty) {
      return current;
    }
  }
  return memory::NULL_INDEX;
}

void Scene::refreshMarkedEdges()
{
  edgesPending_ = false;
  const auto top = rootIndex();
  if (!nodeAt(top)->edgesDirty) {
    return;
  }
  auto current = top;
  while (true) {
    auto child = firstMarkedFrom(nodeAt(current)->firstChild);
    while (child != memory::NULL_INDEX) {
      current = child;
      child = firstMarkedFrom(nodeAt(current)->firstChild);
    }
    while (true) {
      auto* node = nodeAt(current);
      node->subtree = subtreeEdgesOf(current);
      node->edgesDirty = false;
      if (current == top) {
        return;
      }
      const auto sibling = firstMarkedFrom(node->next);
      if (sibling != memory::NULL_INDEX) {
        current = sibling;
        break;
      }
      current = node->parent;
    }
  }
}

void Scene::growSubtreeEdgesUp(std::uint32_t index, Edges added)
{
  for (auto current = index; current != memory::NULL_INDEX;
       current = nodeAt(current)->parent) {
    auto* node = nodeAt(current);
    const auto merged = unite(node->subtree, intersect(added, reachOf(*node)));
    if (merged == node->subtree) {
      break;
    }
    node->subtree = merged;
    added = merged;
  }
}
}
