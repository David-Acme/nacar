#include "render/shape.hxx"

#include "render/display-list.hxx"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nacar::render
{
namespace
{
constexpr double HALF = 0.5;
constexpr double DEEP_INSIDE = -1.0;

double selectRadius(const PreparedRect& shape, double offsetX, double offsetY)
{
  const auto right = offsetX >= 0.0;
  const auto bottom = offsetY >= 0.0;
  if (right) {
    return bottom ? shape.bottomRight : shape.topRight;
  }
  return bottom ? shape.bottomLeft : shape.topLeft;
}

float scaledRadius(float radius, double fraction)
{
  return static_cast<float>(static_cast<double>(radius) * fraction);
}

double ratio(double length, double sum)
{
  return sum > 0.0 ? length / sum : std::numeric_limits<double>::infinity();
}
}

PreparedRect prepare(const RoundedRect& shape)
{
  const auto halfWidth = static_cast<double>(shape.box.width) * HALF;
  const auto halfHeight = static_cast<double>(shape.box.height) * HALF;
  return PreparedRect{
      .centerX = static_cast<double>(shape.box.x) + halfWidth,
      .centerY = static_cast<double>(shape.box.y) + halfHeight,
      .halfWidth = halfWidth,
      .halfHeight = halfHeight,
      .topLeft = static_cast<double>(shape.radii.topLeft),
      .topRight = static_cast<double>(shape.radii.topRight),
      .bottomRight = static_cast<double>(shape.radii.bottomRight),
      .bottomLeft = static_cast<double>(shape.radii.bottomLeft),
      .degenerate = shape.box.width <= 0.0F || shape.box.height <= 0.0F,
  };
}

double coverageAt(const PreparedRect& shape, Point point)
{
  if (shape.degenerate) {
    return 0.0;
  }
  const auto offsetX = static_cast<double>(point.x) - shape.centerX;
  const auto offsetY = static_cast<double>(point.y) - shape.centerY;
  const auto radius = selectRadius(shape, offsetX, offsetY);
  const auto sideX = std::fabs(offsetX) - (shape.halfWidth - radius);
  const auto sideY = std::fabs(offsetY) - (shape.halfHeight - radius);
  if (std::max(sideX, sideY) <= DEEP_INSIDE) {
    return 1.0;
  }
  const auto cornerX = std::max(sideX, 0.0);
  const auto cornerY = std::max(sideY, 0.0);
  const auto outside = std::sqrt(cornerX * cornerX + cornerY * cornerY);
  const auto distance =
      outside + std::min(std::max(sideX, sideY), 0.0) - radius;
  return std::min(std::max(0.5 - distance, 0.0), 1.0);
}

double roundedRectCoverage(const RoundedRect& shape, Point point)
{
  return coverageAt(prepare(shape), point);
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

RoundedRect fitRadii(const RoundedRect& shape)
{
  const auto width = static_cast<double>(shape.box.width);
  const auto height = static_cast<double>(shape.box.height);
  const auto& radii = shape.radii;
  const auto fraction = std::min({
      ratio(width, static_cast<double>(radii.topLeft) +
                       static_cast<double>(radii.topRight)),
      ratio(width, static_cast<double>(radii.bottomLeft) +
                       static_cast<double>(radii.bottomRight)),
      ratio(height, static_cast<double>(radii.topLeft) +
                        static_cast<double>(radii.bottomLeft)),
      ratio(height, static_cast<double>(radii.topRight) +
                        static_cast<double>(radii.bottomRight)),
  });
  if (fraction >= 1.0) {
    return shape;
  }
  return RoundedRect{
      .box = shape.box,
      .radii =
          Radii{
              .topLeft = scaledRadius(radii.topLeft, fraction),
              .topRight = scaledRadius(radii.topRight, fraction),
              .bottomRight = scaledRadius(radii.bottomRight, fraction),
              .bottomLeft = scaledRadius(radii.bottomLeft, fraction),
          },
  };
}
}
