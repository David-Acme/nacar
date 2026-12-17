#include "render/shape.hxx"

#include "render/display-list.hxx"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace nacar::render
{
namespace
{
constexpr double HALF = 0.5;

struct Corner
{
  double signX;
  double signY;
  double radius;
};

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
  const auto boxX = std::fabs(offsetX) - shape.halfWidth;
  const auto boxY = std::fabs(offsetY) - shape.halfHeight;
  const auto outsideX = std::max(boxX, 0.0);
  const auto outsideY = std::max(boxY, 0.0);
  auto distance = std::sqrt(outsideX * outsideX + outsideY * outsideY) +
                  std::min(std::max(boxX, boxY), 0.0);
  const auto corners = std::array<Corner, 4>{
      Corner{.signX = -1.0, .signY = -1.0, .radius = shape.topLeft},
      Corner{.signX = 1.0, .signY = -1.0, .radius = shape.topRight},
      Corner{.signX = 1.0, .signY = 1.0, .radius = shape.bottomRight},
      Corner{.signX = -1.0, .signY = 1.0, .radius = shape.bottomLeft},
  };
  for (const auto& corner : corners) {
    if (corner.radius <= 0.0) {
      continue;
    }
    const auto dx = corner.signX * offsetX - (shape.halfWidth - corner.radius);
    const auto dy = corner.signY * offsetY - (shape.halfHeight - corner.radius);
    if (dx > 0.0 && dy > 0.0) {
      distance =
          std::max(distance, std::sqrt(dx * dx + dy * dy) - corner.radius);
    }
  }
  return std::min(std::max(HALF - distance, 0.0), 1.0);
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
