#include "render/shadow.hxx"

#include "render/deterministic-math.hxx"
#include "render/display-list.hxx"

#include <algorithm>
#include <cmath>

namespace nacar::render
{
namespace
{
constexpr double HALF = 0.5;
constexpr double SIGMA_CUTOFF = 3.0;
constexpr double MIN_SIGMA = 0.001;
constexpr int SAMPLES = 4;

struct ShadowFrame
{
  double halfWidth = 0;
  double halfHeight = 0;
  double corner = 0;
  double sigma = 0;

  double integralX(double x, double y) const
  {
    const auto delta = std::min(halfHeight - corner - std::fabs(y), 0.0);
    const auto curved =
        halfWidth - corner +
        std::sqrt(std::max(0.0, corner * corner - delta * delta));
    const auto scale = std::sqrt(0.5) / sigma;
    return HALF * (erfApproximation((x + curved) * scale) -
                   erfApproximation((x - curved) * scale));
  }
};
}

double shadowCoverage(const ShadowRecord& shadow, Point point)
{
  const auto spread = static_cast<double>(shadow.spread);
  const auto halfWidth = static_cast<double>(shadow.box.width) * HALF + spread;
  const auto halfHeight =
      static_cast<double>(shadow.box.height) * HALF + spread;
  if (halfWidth <= 0.0 || halfHeight <= 0.0) {
    return 0.0;
  }
  const auto centerX = static_cast<double>(shadow.box.x) +
                       static_cast<double>(shadow.box.width) * HALF +
                       static_cast<double>(shadow.offset.x);
  const auto centerY = static_cast<double>(shadow.box.y) +
                       static_cast<double>(shadow.box.height) * HALF +
                       static_cast<double>(shadow.offset.y);
  const auto sigma =
      std::max(static_cast<double>(shadow.blur) * HALF, MIN_SIGMA);
  const auto corner = std::clamp(static_cast<double>(shadow.radius) + spread,
                                 0.0, std::min(halfWidth, halfHeight));
  const auto frame = ShadowFrame{
      .halfWidth = halfWidth,
      .halfHeight = halfHeight,
      .corner = corner,
      .sigma = sigma,
  };
  const auto x = static_cast<double>(point.x) - centerX;
  const auto y = static_cast<double>(point.y) - centerY;
  const auto low = y - halfHeight;
  const auto high = y + halfHeight;
  const auto start = std::min(std::max(-SIGMA_CUTOFF * sigma, low), high);
  const auto end = std::min(std::max(SIGMA_CUTOFF * sigma, low), high);
  const auto step = (end - start) / static_cast<double>(SAMPLES);
  auto sample = start + step * HALF;
  auto value = 0.0;
  for (auto index = 0; index < SAMPLES; ++index) {
    value +=
        frame.integralX(x, y - sample) * gaussianWeight(sample, sigma) * step;
    sample += step;
  }
  return std::min(std::max(value, 0.0), 1.0);
}
}
