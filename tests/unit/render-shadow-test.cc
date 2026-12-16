#include "render/deterministic-math.hxx"
#include "render/display-list.hxx"
#include "render/shadow.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace
{
namespace render = nacar::render;

constexpr double HALF = 0.5;
constexpr double SIGMA_CUTOFF = 3.0;
constexpr double MIN_SIGMA = 0.001;
constexpr double UNIT_SCALE = 1.0 / 9007199254740992.0;
constexpr std::uint64_t MULTIPLIER = 6364136223846793005ULL;
constexpr std::uint64_t INCREMENT = 1442695040888963407ULL;
constexpr std::uint64_t SEED = 0x9E3779B97F4A7C15ULL;
constexpr int SHADOW_COUNT = 150;
constexpr std::int64_t FIRST_COLUMN = -4;
constexpr std::size_t COLUMN_COUNT = 76;
constexpr std::int64_t FIRST_ROW = -4;
constexpr std::int64_t LAST_ROW = 72;
constexpr std::int64_t ROW_STEP = 3;
constexpr std::size_t REGIME_COUNT = 2;

class Random
{
public:
  double next(double low, double high)
  {
    state_ = state_ * MULTIPLIER + INCREMENT;
    const auto unit = static_cast<double>(state_ >> 11U) * UNIT_SCALE;
    return low + (high - low) * unit;
  }

private:
  std::uint64_t state_ = SEED;
};

struct LegacyFrame
{
  double halfWidth = 0;
  double halfHeight = 0;
  double corner = 0;
  double sigma = 0;
};

struct LegacyOffset
{
  double x = 0;
  double y = 0;
};

double legacyIntegral(const LegacyFrame& frame, const LegacyOffset& offset)
{
  const auto delta =
      std::min(frame.halfHeight - frame.corner - std::fabs(offset.y), 0.0);
  const auto curved =
      frame.halfWidth - frame.corner +
      std::sqrt(std::max(0.0, frame.corner * frame.corner - delta * delta));
  const auto scale = std::sqrt(0.5) / frame.sigma;
  return HALF * (render::erfApproximation((offset.x + curved) * scale) -
                 render::erfApproximation((offset.x - curved) * scale));
}

double legacyCoverage(const render::ShadowRecord& shadow, render::Point point)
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
  const auto frame = LegacyFrame{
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
  const auto step = (end - start) / static_cast<double>(render::SHADOW_SAMPLES);
  auto sample = start + step * HALF;
  auto value = 0.0;
  for (auto index = std::size_t{0}; index < render::SHADOW_SAMPLES; ++index) {
    const auto integral =
        legacyIntegral(frame, LegacyOffset{.x = x, .y = y - sample});
    value += integral * render::gaussianWeight(sample, sigma) * step;
    sample += step;
  }
  return std::min(std::max(value, 0.0), 1.0);
}

render::ShadowRecord randomShadow(Random& random)
{
  return render::ShadowRecord{
      .box =
          render::Box{
              .x = static_cast<float>(random.next(-20.0, 60.0)),
              .y = static_cast<float>(random.next(-20.0, 60.0)),
              .width = static_cast<float>(random.next(0.0, 80.0)),
              .height = static_cast<float>(random.next(0.0, 80.0)),
          },
      .radius = static_cast<float>(std::max(random.next(-10.0, 60.0), 0.0)),
      .offset =
          render::Point{
              .x = static_cast<float>(random.next(-10.0, 10.0)),
              .y = static_cast<float>(random.next(-10.0, 10.0)),
          },
      .blur = static_cast<float>(std::max(random.next(-8.0, 40.0), 0.0)),
      .spread = static_cast<float>(random.next(-10.0, 10.0)),
      .color = render::Color{.red = 0, .green = 0, .blue = 0, .alpha = 255},
      .clip = render::RoundedRect{},
  };
}
}

TEST_CASE("the strip coverage equals the per-pixel reference bit for bit")
{
  auto random = Random{};
  auto mismatches = std::size_t{0};
  auto regimes = std::array<std::size_t, REGIME_COUNT>{};
  for (auto index = 0; index < SHADOW_COUNT; ++index) {
    const auto shadow = randomShadow(random);
    const auto strip =
        render::ShadowStrip(shadow,
                            render::ShadowColumns{.first = FIRST_COLUMN,
                                                  .count = COLUMN_COUNT});
    for (auto y = FIRST_ROW; y < LAST_ROW; y += ROW_STEP) {
      const auto row = strip.rowAt(y);
      for (const auto& sample : row.samples) {
        if (row.step != 0.0) {
          ++regimes.at(static_cast<std::size_t>(sample.regime));
        }
      }
      for (auto column = std::size_t{0}; column < COLUMN_COUNT; ++column) {
        const auto point =
            render::pixelCentre(FIRST_COLUMN +
                                    static_cast<std::int64_t>(column),
                                y);
        const auto expected = legacyCoverage(shadow, point);
        if (row.step == 0.0) {
          mismatches += expected == 0.0 ? 0U : 1U;
          continue;
        }
        const auto actual =
            strip.coverage(row, render::ShadowPixel{.column = column,
                                                    .point = point});
        mismatches += actual == expected ? 0U : 1U;
      }
    }
  }
  CHECK(mismatches == 0);
  CHECK(regimes.at(static_cast<std::size_t>(render::ShadowRegime::straight)) >
        0);
  CHECK(regimes.at(static_cast<std::size_t>(render::ShadowRegime::band)) > 0);
}

TEST_CASE("a shadow with no area has no reach and no coverage rows")
{
  const auto shadow = render::ShadowRecord{
      .box = render::Box{.x = 4, .y = 4, .width = 0, .height = 8},
      .radius = 2,
      .offset = render::Point{},
      .blur = 6,
      .spread = 0,
      .color = render::Color{.red = 0, .green = 0, .blue = 0, .alpha = 255},
      .clip = render::RoundedRect{},
  };
  const auto strip =
      render::ShadowStrip(shadow, render::ShadowColumns{.first = 0,
                                                        .count = COLUMN_COUNT});
  CHECK(strip.rowAt(6).step == 0.0);
  CHECK(render::shadowReach(shadow).left > render::shadowReach(shadow).right);
}

TEST_CASE("a shadow reach is ordered vertically wherever it is not empty")
{
  auto random = Random{};
  auto populated = std::size_t{0};
  auto disordered = std::size_t{0};
  for (auto index = 0; index < SHADOW_COUNT; ++index) {
    const auto reach = render::shadowReach(randomShadow(random));
    if (reach.left > reach.right) {
      continue;
    }
    ++populated;
    disordered += reach.top > reach.bottom ? 1U : 0U;
  }
  CHECK(populated > 0);
  CHECK(disordered == 0);
}
