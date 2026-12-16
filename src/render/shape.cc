#include "render/shape.hxx"

#include "render/display-list.hxx"

#include <algorithm>
#include <cmath>

namespace nacar::render
{
namespace
{
constexpr double HALF = 0.5;

struct Offset
{
  double x = 0;
  double y = 0;
};

double selectRadius(const Radii& radii, const Offset& offset)
{
  const auto right = offset.x >= 0.0;
  const auto bottom = offset.y >= 0.0;
  if (right) {
    return static_cast<double>(bottom ? radii.bottomRight : radii.topRight);
  }
  return static_cast<double>(bottom ? radii.bottomLeft : radii.topLeft);
}

double signedDistance(const RoundedRect& shape, Point point)
{
  const auto halfWidth = static_cast<double>(shape.box.width) * HALF;
  const auto halfHeight = static_cast<double>(shape.box.height) * HALF;
  const auto centerX = static_cast<double>(shape.box.x) + halfWidth;
  const auto centerY = static_cast<double>(shape.box.y) + halfHeight;
  const auto offset = Offset{
      .x = static_cast<double>(point.x) - centerX,
      .y = static_cast<double>(point.y) - centerY,
  };
  const auto radius = selectRadius(shape.radii, offset);
  const auto ax = std::fabs(offset.x) - (halfWidth - radius);
  const auto ay = std::fabs(offset.y) - (halfHeight - radius);
  const auto cornerX = std::max(ax, 0.0);
  const auto cornerY = std::max(ay, 0.0);
  const auto outside = std::sqrt(cornerX * cornerX + cornerY * cornerY);
  return outside + std::min(std::max(ax, ay), 0.0) - radius;
}
}

double roundedRectCoverage(const RoundedRect& shape, Point point)
{
  if (shape.box.width <= 0.0F || shape.box.height <= 0.0F) {
    return 0.0;
  }
  return std::min(std::max(0.5 - signedDistance(shape, point), 0.0), 1.0);
}

RoundedRect insetRoundedRect(const RoundedRect& shape, float inset)
{
  return RoundedRect{
      .box =
          Box{
              .x = shape.box.x + inset,
              .y = shape.box.y + inset,
              .width = shape.box.width - 2.0F * inset,
              .height = shape.box.height - 2.0F * inset,
          },
      .radii =
          Radii{
              .topLeft = std::max(shape.radii.topLeft - inset, 0.0F),
              .topRight = std::max(shape.radii.topRight - inset, 0.0F),
              .bottomRight = std::max(shape.radii.bottomRight - inset, 0.0F),
              .bottomLeft = std::max(shape.radii.bottomLeft - inset, 0.0F),
          },
  };
}
}
