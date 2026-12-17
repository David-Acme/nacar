#pragma once

#include "render/paint.hxx"
#include "scene/geometry.hxx"

#include <cstddef>
#include <span>
#include <vector>

namespace nacar::frame
{
inline constexpr std::size_t MAX_REPAINT_RECTS = 4;

struct RepaintInput
{
  std::span<const Frame> damage;
  render::PixelRect surface;
};

void repaintRects(const RepaintInput& input,
                  std::vector<render::PixelRect>& rects);
}
