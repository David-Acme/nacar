#include "base/time/zone-fields.hxx"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fmt/format.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <nacar/test/fixed-zone.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>

namespace nacar::test
{
namespace
{
constexpr int MINUTES_PER_HOUR = 60;
constexpr std::chrono::minutes MAX_OFFSET{23 * MINUTES_PER_HOUR + 59};
constexpr std::chrono::minutes MIN_OFFSET{-(23 * MINUTES_PER_HOUR + 59)};

std::string nameOf(std::chrono::minutes offset)
{
  if (offset == std::chrono::minutes{0}) {
    return "UTC";
  }
  const auto isNegative = offset < std::chrono::minutes{0};
  const auto magnitude = isNegative ? -offset : offset;
  return fmt::format("UTC{}{:02}:{:02}", isNegative ? '-' : '+',
                     magnitude.count() / MINUTES_PER_HOUR,
                     magnitude.count() % MINUTES_PER_HOUR);
}

std::int64_t secondsOf(std::chrono::minutes offset)
{
  return std::chrono::seconds{offset}.count();
}

Result<Instant> shifted(Result<std::int64_t> local, std::chrono::minutes offset)
{
  if (!local) {
    return tl::unexpected<Error>{local.error()};
  }
  return zone_fields::instantOfSeconds(*local - secondsOf(offset));
}

std::int64_t localAt(Instant instant, std::chrono::minutes offset)
{
  return zone_fields::wholeSecondsOf(instant) + secondsOf(offset);
}
}

FixedZone::FixedZone(std::chrono::minutes offset)
    : offset_{std::clamp(offset, MIN_OFFSET, MAX_OFFSET)},
      name_{nameOf(offset_)}
{
}

std::string_view FixedZone::name() const
{
  return name_;
}

Result<Instant> FixedZone::toInstant(const ToInstantInput& input) const
{
  return shifted(zone_fields::localSecondsOf(input.date, input.time), offset_);
}

Result<Instant> FixedZone::startOfDay(CivilDate date) const
{
  return shifted(zone_fields::localSecondsOf(date, CivilTime{}), offset_);
}

CivilDate FixedZone::dateOf(Instant instant) const
{
  return zone_fields::civilDateOf(localAt(instant, offset_));
}

CivilTime FixedZone::timeOf(Instant instant) const
{
  return zone_fields::civilTimeOf(localAt(instant, offset_));
}

std::chrono::minutes FixedZone::offsetAt(Instant) const
{
  return offset_;
}
}
