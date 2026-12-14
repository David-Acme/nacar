#pragma once

#include <chrono>
#include <nacar/base/time/time-zone.hxx>
#include <string>
#include <string_view>

namespace nacar::test
{
class FixedZone final : public TimeZone
{
public:
  explicit FixedZone(std::chrono::minutes offset);

  std::string_view name() const override;
  Result<Instant> toInstant(const ToInstantInput& input) const override;
  Result<Instant> startOfDay(CivilDate date) const override;
  CivilDate dateOf(Instant instant) const override;
  CivilTime timeOf(Instant instant) const override;
  std::chrono::minutes offsetAt(Instant instant) const override;

private:
  std::chrono::minutes offset_;
  std::string name_;
};
}
