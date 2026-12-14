#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <nacar/base/time/instant.hxx>
#include <nacar/test/manual-clock.hxx>

TEST_CASE("ManualClock moves only when the test advances it")
{
  auto clock = nacar::test::ManualClock{nacar::instantFromEpochMs(1'000)};

  clock.advance(nacar::Duration{250});

  CHECK(nacar::epochMs(clock.now()) == 1'250);
  CHECK(clock.steady().time_since_epoch() == std::chrono::milliseconds{1'250});
}
