#pragma once

#include <cstddef>
#include <nacar/layout/layout-tree.hxx>
#include <vector>

namespace nacar::scene
{
inline constexpr std::size_t MAX_DAMAGE_RECTS = 8;

void addDamage(std::vector<Frame>& rects, const Frame& rect);
}
