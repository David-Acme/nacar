#include "render/gradient.hxx"

#include "render/blend.hxx"
#include "render/deterministic-math.hxx"
#include "render/display-list.hxx"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace nacar::render
{
namespace
{
constexpr double FULL_TURN = 6.28318530717958647692;

double clampUnit(double value)
{
  return std::min(std::max(value, 0.0), 1.0);
}

double linearParameter(const Gradient& gradient, Point point)
{
  const auto dx = static_cast<double>(gradient.end.x) -
                  static_cast<double>(gradient.start.x);
  const auto dy = static_cast<double>(gradient.end.y) -
                  static_cast<double>(gradient.start.y);
  const auto px =
      static_cast<double>(point.x) - static_cast<double>(gradient.start.x);
  const auto py =
      static_cast<double>(point.y) - static_cast<double>(gradient.start.y);
  return clampUnit((px * dx + py * dy) / (dx * dx + dy * dy));
}

double radialParameter(const Gradient& gradient, Point point)
{
  const auto px =
      static_cast<double>(point.x) - static_cast<double>(gradient.start.x);
  const auto py =
      static_cast<double>(point.y) - static_cast<double>(gradient.start.y);
  return clampUnit(std::sqrt(px * px + py * py) /
                   static_cast<double>(gradient.radius));
}

double conicParameter(const Gradient& gradient, Point point)
{
  const auto px =
      static_cast<double>(point.x) - static_cast<double>(gradient.start.x);
  const auto py =
      static_cast<double>(point.y) - static_cast<double>(gradient.start.y);
  const auto turns = atan2Deterministic(py, px) / FULL_TURN -
                     static_cast<double>(gradient.startTurn);
  return turns - std::floor(turns);
}

double parameter(const Gradient& gradient, Point point)
{
  switch (gradient.kind) {
    case GradientKind::linear:
      return linearParameter(gradient, point);
    case GradientKind::radial:
      return radialParameter(gradient, point);
    case GradientKind::conic:
      return conicParameter(gradient, point);
  }
  return 0.0;
}

struct Segment
{
  Premultiplied from;
  Premultiplied to;
  double fraction = 0;
};

Premultiplied mix(const Segment& segment)
{
  const auto channel = [fraction = segment.fraction](std::uint8_t first,
                                                     std::uint8_t second) {
    const auto start = static_cast<double>(first);
    const auto end = static_cast<double>(second);
    return byteFromLevel(start + (end - start) * fraction);
  };
  const auto alpha = channel(segment.from.alpha, segment.to.alpha);
  return Premultiplied{
      .red = std::min(channel(segment.from.red, segment.to.red), alpha),
      .green = std::min(channel(segment.from.green, segment.to.green), alpha),
      .blue = std::min(channel(segment.from.blue, segment.to.blue), alpha),
      .alpha = alpha,
  };
}

Premultiplied colourAt(std::span<const GradientStop> stops, double position)
{
  if (position <= static_cast<double>(stops.front().offset)) {
    return premultiply(stops.front().color);
  }
  for (std::size_t index = 0; index + 1 < stops.size(); ++index) {
    const auto low = static_cast<double>(stops[index].offset);
    const auto high = static_cast<double>(stops[index + 1].offset);
    if (position < high) {
      return mix(Segment{
          .from = premultiply(stops[index].color),
          .to = premultiply(stops[index + 1].color),
          .fraction = (position - low) / (high - low),
      });
    }
  }
  return premultiply(stops.back().color);
}
}

Premultiplied sampleGradient(const GradientSample& sample)
{
  const auto stops = sample.stops.subspan(sample.gradient.firstStop,
                                          sample.gradient.stopCount);
  return colourAt(stops, parameter(sample.gradient, sample.point));
}
}
