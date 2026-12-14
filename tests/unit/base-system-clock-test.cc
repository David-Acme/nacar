#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <nacar/base/time/clock.hxx>
#include <nacar/base/time/instant.hxx>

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
