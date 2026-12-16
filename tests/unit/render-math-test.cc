#include "render/deterministic-math.hxx"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

namespace
{
namespace render = nacar::render;

constexpr double PI_VALUE = std::numbers::pi;
constexpr double ERF_TOLERANCE = 2.0e-7;
constexpr double EXP_TOLERANCE = 1.0e-9;
constexpr double ATAN_TOLERANCE = 1.0e-9;
}

TEST_CASE(
    "the erf approximation stays within its documented error of the reference")
{
  auto worst = 0.0;
  for (auto step = -6000; step <= 6000; ++step) {
    const auto x = static_cast<double>(step) / 1000.0;
    const auto error = std::fabs(render::erfApproximation(x) - std::erf(x));
    if (error > worst) {
      worst = error;
    }
  }
  CHECK(worst <= ERF_TOLERANCE);
}

TEST_CASE("the erf approximation is exactly odd and zero at zero")
{
  CHECK(std::fabs(render::erfApproximation(0.0)) <= ERF_TOLERANCE);
  for (auto step = 1; step <= 500; ++step) {
    const auto x = static_cast<double>(step) / 77.0;
    CHECK(render::erfApproximation(-x) == -render::erfApproximation(x));
  }
}

TEST_CASE("the erf approximation saturates at plus and minus one")
{
  CHECK(render::erfApproximation(50.0) == Catch::Approx(1.0).margin(1.0e-12));
  CHECK(render::erfApproximation(-50.0) == Catch::Approx(-1.0).margin(1.0e-12));
}

TEST_CASE(
    "the exponential matches the reference for the arguments the shadow uses")
{
  for (auto step = 0; step <= 2000; ++step) {
    const auto t = static_cast<double>(step) / 100.0;
    const auto expected = std::exp(-t);
    CHECK(std::fabs(render::expNegative(t) - expected) <=
          EXP_TOLERANCE * expected + 1.0e-300);
  }
}

TEST_CASE("the exponential is one at zero")
{
  CHECK(render::expNegative(0.0) == 1.0);
}

TEST_CASE("the exponential is zero past its cutoff instead of overflowing")
{
  CHECK(render::expNegative(1.0e4) == 0.0);
  CHECK(render::expNegative(1.0e7) == 0.0);
  CHECK(render::gaussianWeight(45.0, 0.001) == 0.0);
  CHECK(std::fabs(render::expNegative(60.0) - std::exp(-60.0)) <=
        EXP_TOLERANCE * std::exp(-60.0));
}

TEST_CASE("the exponential is exactly zero just past its cutoff")
{
  CHECK(render::expNegative(61.0) == 0.0);
}

TEST_CASE("the Gaussian weight integrates to one over three sigmas")
{
  const auto sigma = 2.5;
  auto sum = 0.0;
  const auto step = 0.001;
  for (auto index = 0; index < 15000; ++index) {
    const auto x = -3.0 * sigma + static_cast<double>(index) * step;
    sum += render::gaussianWeight(x + 0.5 * step, sigma) * step;
  }
  CHECK(sum == Catch::Approx(0.9973).margin(1.0e-3));
  CHECK(
      render::gaussianWeight(0.0, sigma) ==
      Catch::Approx(1.0 / (std::sqrt(2.0 * PI_VALUE) * sigma)).margin(1.0e-12));
}

TEST_CASE(
    "the deterministic angle matches the reference on a grid of directions")
{
  auto worst = 0.0;
  for (auto step = 0; step < 720; ++step) {
    const auto angle =
        -PI_VALUE + 2.0 * PI_VALUE * static_cast<double>(step) / 720.0;
    const auto x = std::cos(angle) * 3.0;
    const auto y = std::sin(angle) * 3.0;
    const auto error =
        std::fabs(render::atan2Deterministic(y, x) - std::atan2(y, x));
    if (error > worst) {
      worst = error;
    }
  }
  CHECK(worst <= ATAN_TOLERANCE);
}

TEST_CASE("the deterministic angle is exact on the axes and at the origin")
{
  CHECK(render::atan2Deterministic(0.0, 0.0) == 0.0);
  CHECK(render::atan2Deterministic(0.0, 5.0) == 0.0);
  CHECK(render::atan2Deterministic(0.0, -5.0) == PI_VALUE);
  CHECK(render::atan2Deterministic(4.0, 0.0) == 0.5 * PI_VALUE);
  CHECK(render::atan2Deterministic(-4.0, 0.0) == -0.5 * PI_VALUE);
  CHECK(render::atan2Deterministic(-0.0, 1.0) == 0.0);
}

TEST_CASE("the deterministic angle handles extreme ratios")
{
  CHECK(render::atan2Deterministic(1.0e-300, 1.0) ==
        Catch::Approx(0.0).margin(1.0e-12));
  CHECK(render::atan2Deterministic(1.0e300, 1.0) ==
        Catch::Approx(0.5 * PI_VALUE).margin(1.0e-9));
  CHECK(render::atan2Deterministic(-1.0e300, -1.0) ==
        Catch::Approx(-0.5 * PI_VALUE).margin(1.0e-9));
}

TEST_CASE(
    "the deterministic angle keeps its series accuracy at the octant edge")
{
  const auto edge = std::tan(PI_VALUE / 8.0);
  CHECK(render::atan2Deterministic(edge, 1.0) ==
        Catch::Approx(std::atan(edge)).margin(5.0e-12));
}
