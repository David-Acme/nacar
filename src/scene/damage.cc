#include "scene/damage.hxx"

#include "scene/geometry.hxx"

#include <cstddef>
#include <nacar/layout/layout-tree.hxx>
#include <vector>

namespace nacar::scene
{
void addDamage(std::vector<Frame>& rects, const Frame& rect)
{
  if (isEmpty(rect)) {
    return;
  }
  auto merged = rect;
  auto index = std::size_t{0};
  while (index < rects.size()) {
    if (overlaps(rects[index], merged)) {
      merged = unite(rects[index], merged);
      rects[index] = rects.back();
      rects.pop_back();
      index = 0;
    }
    else {
      ++index;
    }
  }
  rects.push_back(merged);
  if (rects.size() > MAX_DAMAGE_RECTS) {
    auto bounding = rects.front();
    for (const auto& other : rects) {
      bounding = unite(bounding, other);
    }
    rects.clear();
    rects.push_back(bounding);
  }
}
}
