#pragma once

#include <nacar/base/time/clock.hxx>

namespace nacar::test
{
class ManualClock final : public Clock
{
public:
  explicit ManualClock(Instant start) : now_{start} {}

  Instant now() const override { return now_; }

  SteadyTime steady() const override
  {
    return SteadyTime{now_.time_since_epoch()};
  }

  void advance(Duration step) { now_ += step; }

private:
  Instant now_;
};
}
