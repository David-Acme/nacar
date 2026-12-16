#include "frame/repaint-rects.hxx"

#include "render/paint.hxx"
#include "scene/geometry.hxx"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace nacar::frame
{
namespace
{
double clampTo(double value, double low, double high)
{
  return std::min(std::max(value, low), high);
}

bool isFinite(const Frame& frame)
{
  return std::isfinite(frame.x) && std::isfinite(frame.y) &&
         std::isfinite(frame.width) && std::isfinite(frame.height);
}

render::PixelRect pixelsOf(const Frame& frame, const render::PixelRect& surface)
{
  const auto left = static_cast<double>(surface.x);
  const auto top = static_cast<double>(surface.y);
  const auto right = left + static_cast<double>(surface.width);
  const auto bottom = top + static_cast<double>(surface.height);
  const auto x0 = static_cast<double>(frame.x);
  const auto y0 = static_cast<double>(frame.y);
  const auto x1 = x0 + static_cast<double>(frame.width);
  const auto y1 = y0 + static_cast<double>(frame.height);
  const auto pixelLeft = clampTo(std::floor(x0), left, right);
  const auto pixelTop = clampTo(std::floor(y0), top, bottom);
  const auto pixelRight = clampTo(std::ceil(x1), left, right);
  const auto pixelBottom = clampTo(std::ceil(y1), top, bottom);
  return render::PixelRect{
      .x = static_cast<std::int32_t>(pixelLeft),
      .y = static_cast<std::int32_t>(pixelTop),
      .width = static_cast<std::int32_t>(pixelRight - pixelLeft),
      .height = static_cast<std::int32_t>(pixelBottom - pixelTop),
  };
}

void addRect(const Frame& frame, const render::PixelRect& surface,
             std::vector<render::PixelRect>& rects)
{
  if (!isFinite(frame)) {
    rects.push_back(surface);
    return;
  }
  if (scene::isEmpty(frame)) {
    return;
  }
  const auto pixels = pixelsOf(frame, surface);
  if (pixels.width > 0 && pixels.height > 0) {
    rects.push_back(pixels);
  }
}

render::PixelRect unionOf(const render::PixelRect& first,
                          const render::PixelRect& second)
{
  const auto left = std::min(first.x, second.x);
  const auto top = std::min(first.y, second.y);
  const auto right = std::max(first.x + first.width, second.x + second.width);
  const auto bottom =
      std::max(first.y + first.height, second.y + second.height);
  return render::PixelRect{
      .x = left,
      .y = top,
      .width = right - left,
      .height = bottom - top,
  };
}
}

void repaintRects(const RepaintInput& input,
                  std::vector<render::PixelRect>& rects)
{
  rects.clear();
  for (const auto& frame : input.damage) {
    addRect(frame, input.surface, rects);
  }
  if (rects.size() > MAX_REPAINT_RECTS) {
    auto bound = rects.front();
    for (const auto& rect : rects) {
      bound = unionOf(bound, rect);
    }
    rects.front() = bound;
    rects.resize(1U);
  }
}
}
