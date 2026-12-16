#include "render/deterministic-math.hxx"

#include <cmath>
#include <numbers>

namespace nacar::render
{
namespace
{
constexpr double PI = std::numbers::pi;
constexpr double HALF_PI = 1.57079632679489661923;
constexpr double QUARTER_PI = 0.78539816339744830962;
constexpr double TAN_EIGHTH_PI = 0.41421356237309504880;
constexpr double SQRT_TWO_PI = 2.50662827463100050242;
constexpr double EXP_SCALE = 1024.0;
constexpr int EXP_SQUARINGS = 10;
constexpr int ATAN_TERMS = 12;
constexpr double EXP_CUTOFF = 60.0;

double atanSeries(double w)
{
  const auto squared = w * w;
  auto sum = 1.0 / static_cast<double>(2 * ATAN_TERMS + 1);
  for (auto term = ATAN_TERMS - 1; term >= 0; --term) {
    sum = 1.0 / static_cast<double>(2 * term + 1) - squared * sum;
  }
  return w * sum;
}

double atanUnit(double z)
{
  if (z > TAN_EIGHTH_PI) {
    return QUARTER_PI + atanSeries((z - 1.0) / (z + 1.0));
  }
  return atanSeries(z);
}
}

double erfApproximation(double x)
{
  const auto magnitude = std::fabs(x);
  const auto t = 1.0 / (1.0 + 0.5 * magnitude);
  const auto polynomial =
      1.00002368 +
      t * (0.37409196 +
           t * (0.09678418 +
                t * (-0.18628806 +
                     t * (0.27886807 +
                          t * (-1.13520398 +
                               t * (1.48851587 +
                                    t * (-0.82215223 + t * 0.17087277)))))));
  const auto exponent = magnitude * magnitude + 1.26551223 - t * polynomial;
  const auto complementary =
      exponent > EXP_CUTOFF ? 0.0 : t * expNegative(exponent);
  return x < 0.0 ? complementary - 1.0 : 1.0 - complementary;
}

double expNegative(double t)
{
  if (t > EXP_CUTOFF) {
    return 0.0;
  }
  const auto u = t / EXP_SCALE;
  auto series = 1.0 / 720.0;
  series = -1.0 / 120.0 + u * series;
  series = 1.0 / 24.0 + u * series;
  series = -1.0 / 6.0 + u * series;
  series = 0.5 + u * series;
  series = -1.0 + u * series;
  series = 1.0 + u * series;
  for (auto squaring = 0; squaring < EXP_SQUARINGS; ++squaring) {
    series = series * series;
  }
  return series;
}

double gaussianWeight(double x, double sigma)
{
  return expNegative(x * x / (2.0 * sigma * sigma)) / (SQRT_TWO_PI * sigma);
}

double atan2Deterministic(double y, double x)
{
  const auto absY = std::fabs(y);
  const auto absX = std::fabs(x);
  if (absX == 0.0 && absY == 0.0) {
    return 0.0;
  }
  const auto angle =
      absY <= absX ? atanUnit(absY / absX) : HALF_PI - atanUnit(absX / absY);
  const auto result = x < 0.0 ? PI - angle : angle;
  return y < 0.0 ? -result : result;
}
}
