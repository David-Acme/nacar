#include "render/shadow.hxx"

#include "render/deterministic-math.hxx"
#include "render/display-list.hxx"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace nacar::render
{
namespace
{
constexpr double HALF = 0.5;
constexpr double SIGMA_CUTOFF = 3.0;
constexpr double MIN_SIGMA = 0.001;

struct CurvedAtSpec
{
  double halfWidth = 0.0;
  double corner = 0.0;
  double delta = 0.0;
};

double curvedAt(CurvedAtSpec spec)
{
  const auto [halfWidth, corner, delta] = spec;
  return halfWidth - corner +
         std::sqrt(std::max(0.0, corner * corner - delta * delta));
}

double centreX(const ShadowRecord& shadow)
{
  return static_cast<double>(shadow.box.x) +
         static_cast<double>(shadow.box.width) * HALF +
         static_cast<double>(shadow.offset.x);
}

double centreY(const ShadowRecord& shadow)
{
  return static_cast<double>(shadow.box.y) +
         static_cast<double>(shadow.box.height) * HALF +
         static_cast<double>(shadow.offset.y);
}
}

ShadowReach shadowReach(const ShadowRecord& shadow)
{
  const auto spread = static_cast<double>(shadow.spread);
  const auto halfWidth = static_cast<double>(shadow.box.width) * HALF + spread;
  const auto halfHeight =
      static_cast<double>(shadow.box.height) * HALF + spread;
  if (halfWidth <= 0.0 || halfHeight <= 0.0) {
    return ShadowReach{};
  }
  const auto reach =
      SIGMA_CUTOFF *
      std::max(static_cast<double>(shadow.blur) * HALF, MIN_SIGMA);
  return ShadowReach{
      .left = centreX(shadow) - halfWidth - reach,
      .right = centreX(shadow) + halfWidth + reach,
      .top = centreY(shadow) - halfHeight - reach,
      .bottom = centreY(shadow) + halfHeight + reach,
  };
}

ShadowStrip::ShadowStrip(const ShadowRecord& shadow, ShadowColumns columns)
{
  const auto spread = static_cast<double>(shadow.spread);
  halfWidth_ = static_cast<double>(shadow.box.width) * HALF + spread;
  halfHeight_ = static_cast<double>(shadow.box.height) * HALF + spread;
  if (halfWidth_ <= 0.0 || halfHeight_ <= 0.0) {
    return;
  }
  centerX_ = centreX(shadow);
  centerY_ = centreY(shadow);
  sigma_ = std::max(static_cast<double>(shadow.blur) * HALF, MIN_SIGMA);
  corner_ = std::clamp(static_cast<double>(shadow.radius) + spread, 0.0,
                       std::min(halfWidth_, halfHeight_));
  scale_ = std::sqrt(0.5) / sigma_;
  const auto straightCurved = curvedAt(
      CurvedAtSpec{.halfWidth = halfWidth_, .corner = corner_, .delta = 0.0});
  for (auto index = std::size_t{0}; index < columns.count; ++index) {
    const auto x =
        static_cast<double>(
            pixelCentre(columns.first + static_cast<std::int64_t>(index), 0)
                .x) -
        centerX_;
    straight_.at(index) = integralAt(x, straightCurved);
  }
}

double ShadowStrip::integralAt(double x, double curved) const
{
  return HALF * (erfApproximation((x + curved) * scale_) -
                 erfApproximation((x - curved) * scale_));
}

ShadowRow ShadowStrip::rowAt(std::int64_t row) const
{
  auto result = ShadowRow{};
  if (halfWidth_ <= 0.0 || halfHeight_ <= 0.0) {
    return result;
  }
  const auto y = static_cast<double>(pixelCentre(0, row).y) - centerY_;
  const auto low = y - halfHeight_;
  const auto high = y + halfHeight_;
  const auto start = std::min(std::max(-SIGMA_CUTOFF * sigma_, low), high);
  const auto end = std::min(std::max(SIGMA_CUTOFF * sigma_, low), high);
  result.step = (end - start) / static_cast<double>(SHADOW_SAMPLES);
  auto sample = start + result.step * HALF;
  for (auto& entry : result.samples) {
    const auto delta =
        std::min(halfHeight_ - corner_ - std::fabs(y - sample), 0.0);
    entry.weight = gaussianWeight(sample, sigma_);
    if (delta == 0.0) {
      entry.regime = ShadowRegime::straight;
    }
    else {
      entry.regime = ShadowRegime::band;
      entry.curved = curvedAt(CurvedAtSpec{.halfWidth = halfWidth_,
                                           .corner = corner_,
                                           .delta = delta});
    }
    sample += result.step;
  }
  return result;
}

double ShadowStrip::coverage(const ShadowRow& row, ShadowPixel pixel) const
{
  const auto x = static_cast<double>(pixel.point.x) - centerX_;
  auto value = 0.0;
  for (const auto& entry : row.samples) {
    const auto integral = entry.regime == ShadowRegime::straight
                              ? straight_.at(pixel.column)
                              : integralAt(x, entry.curved);
    value += integral * entry.weight * row.step;
  }
  return std::min(std::max(value, 0.0), 1.0);
}
}
