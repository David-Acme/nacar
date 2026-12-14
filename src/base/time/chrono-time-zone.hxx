#pragma once

#include <chrono>
#include <cstdint>
#include <nacar/base/time/time-zone.hxx>
#include <string_view>

namespace nacar
{
class ChronoTimeZone final : public TimeZone
{
public:
  explicit ChronoTimeZone(const std::chrono::time_zone& zone);

  std::string_view name() const override;
  Result<Instant> toInstant(const ToInstantInput& input) const override;
  Result<Instant> startOfDay(CivilDate date) const override;
  CivilDate dateOf(Instant instant) const override;
  CivilTime timeOf(Instant instant) const override;
  std::chrono::minutes offsetAt(Instant instant) const override;

private:
  std::int64_t localSecondsAt(Instant instant) const;
  std::chrono::seconds offsetSecondsAt(std::int64_t utcSeconds) const;

  const std::chrono::time_zone& zone_;
};
}
