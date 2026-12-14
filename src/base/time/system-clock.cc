#include <chrono>
#include <nacar/base/time/clock.hxx>
#include <nacar/base/time/instant.hxx>

namespace nacar
{
Instant SystemClock::now() const
{
  return std::chrono::time_point_cast<Duration>(
      std::chrono::system_clock::now());
}

SteadyTime SystemClock::steady() const
{
  return std::chrono::steady_clock::now();
}
}
