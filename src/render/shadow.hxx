#pragma once

#include "render/display-list.hxx"

#include <array>
#include <cstddef>
#include <cstdint>

namespace nacar::render
{
inline constexpr std::size_t SHADOW_STRIP_COLUMNS = 128;
inline constexpr std::size_t SHADOW_SAMPLES = 4;

enum class ShadowRegime
{
  straight,
  outside,
  band,
};

struct ShadowSample
{
  ShadowRegime regime = ShadowRegime::straight;
  double weight = 0;
  double curved = 0;
};

struct ShadowRow
{
  std::array<ShadowSample, SHADOW_SAMPLES> samples{};
  double step = 0;
};

struct ShadowReach
{
  double left = 0;
  double right = -1;
  double top = 0;
  double bottom = -1;
};

ShadowReach shadowReach(const ShadowRecord& shadow);

struct ShadowColumns
{
  std::int64_t first = 0;
  std::size_t count = 0;
};

struct ShadowPixel
{
  std::size_t column = 0;
  Point point;
};

class ShadowStrip
{
public:
  ShadowStrip(const ShadowRecord& shadow, ShadowColumns columns);
  ShadowRow rowAt(std::int64_t row) const;
  double coverage(const ShadowRow& row, ShadowPixel pixel) const;

private:
  double integralAt(double x, double curved) const;

  double halfWidth = 0;
  double halfHeight = 0;
  double corner = 0;
  double sigma = 0;
  double scale = 0;
  double centerX = 0;
  double centerY = 0;
  std::array<double, SHADOW_STRIP_COLUMNS> straight{};
  std::array<double, SHADOW_STRIP_COLUMNS> outside{};
};
}
