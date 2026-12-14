#pragma once

#include <nacar/base/time/instant.hxx>

namespace nacar
{
class Clock
{
public:
  virtual ~Clock() = default;
  virtual Instant now() const = 0;
  virtual SteadyTime steady() const = 0;
};

class SystemClock final : public Clock
{
public:
  Instant now() const override;
  SteadyTime steady() const override;
};
}
