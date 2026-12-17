#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <ctime>
#include <nacar/base/time/clock.hxx>
#include <nacar/base/time/instant.hxx>

namespace
{
constexpr std::int64_t MS_PER_SECOND = 1000;
constexpr std::int64_t NS_PER_MS = 1000000;
constexpr std::int64_t WALL_CLOCK_TOLERANCE_MS = MS_PER_SECOND;

std::int64_t toMs(const std::timespec& time)
{
  return static_cast<std::int64_t>(time.tv_sec) * MS_PER_SECOND +
         static_cast<std::int64_t>(time.tv_nsec) / NS_PER_MS;
}
}

TEST_CASE("SystemClock reports a wall time after 2020")
{
  const auto clock = nacar::SystemClock{};

  CHECK(nacar::epochMs(clock.now()) > std::int64_t{1577836800000});
}

TEST_CASE("SystemClock steady time never goes backwards")
{
  const auto clock = nacar::SystemClock{};
  const auto first = clock.steady();
  const auto second = clock.steady();

  CHECK(second >= first);
}

TEST_CASE(
    "SystemClock now falls within a tolerance of the C wall clock readings")
{
  const auto clock = nacar::SystemClock{};
  auto before = std::timespec{};
  auto after = std::timespec{};
  REQUIRE(std::timespec_get(&before, TIME_UTC) == TIME_UTC);
  const auto reading = nacar::epochMs(clock.now());
  REQUIRE(std::timespec_get(&after, TIME_UTC) == TIME_UTC);

  CHECK(reading >= toMs(before) - WALL_CLOCK_TOLERANCE_MS);
  CHECK(reading <= toMs(after) + WALL_CLOCK_TOLERANCE_MS);
}
