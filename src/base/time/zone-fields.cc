#include "base/time/zone-fields.hxx"

#include <chrono>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>

namespace nacar::zone_fields
{
namespace
{
constexpr std::int64_t MS_PER_SECOND = 1000;
constexpr std::int64_t SECONDS_PER_MINUTE = 60;
constexpr std::int64_t SECONDS_PER_HOUR = 3600;
constexpr std::int64_t SECONDS_PER_DAY = 86400;
constexpr std::int64_t HOURS_PER_DAY = 24;
constexpr std::int64_t MAX_YEAR = 9999;

std::int64_t floorDiv(std::int64_t value, std::int64_t divisor)
{
  const auto quotient = value / divisor;
  return value % divisor < 0 ? quotient - 1 : quotient;
}
}

std::int64_t wholeSecondsOf(Instant instant)
{
  return floorDiv(epochMs(instant), MS_PER_SECOND);
}

Result<std::int64_t> localSecondsOf(CivilDate date, CivilTime time)
{
  if (!date.ok() || date.year() < std::chrono::year{0} ||
      date.year() > std::chrono::year{MAX_YEAR}) {
    return fail(time_errors::INVALID_DATE);
  }
  if (time.is_negative() || time.hours() >= std::chrono::hours{HOURS_PER_DAY}) {
    return fail(time_errors::INVALID_TIME);
  }
  const auto days = static_cast<std::int64_t>(
      std::chrono::sys_days{date}.time_since_epoch().count());
  const auto secondsOfDay =
      static_cast<std::int64_t>(time.hours().count()) * SECONDS_PER_HOUR +
      static_cast<std::int64_t>(time.minutes().count()) * SECONDS_PER_MINUTE;
  return days * SECONDS_PER_DAY + secondsOfDay;
}

Result<Instant> instantOfSeconds(std::int64_t seconds)
{
  if (seconds < FIRST_SUPPORTED_SECOND || seconds > LAST_SUPPORTED_SECOND) {
    return fail(time_errors::INSTANT_OUT_OF_RANGE);
  }
  return instantFromEpochMs(seconds * MS_PER_SECOND);
}

CivilDate civilDateOf(std::int64_t localSeconds)
{
  const auto days = floorDiv(localSeconds, SECONDS_PER_DAY);
  if (days < floorDiv(FIRST_SUPPORTED_SECOND, SECONDS_PER_DAY) ||
      days > floorDiv(LAST_SUPPORTED_SECOND, SECONDS_PER_DAY)) {
    return CivilDate{};
  }
  return CivilDate{
      std::chrono::sys_days{std::chrono::days{static_cast<int>(days)}}};
}

CivilTime civilTimeOf(std::int64_t localSeconds)
{
  const auto secondOfDay =
      localSeconds - floorDiv(localSeconds, SECONDS_PER_DAY) * SECONDS_PER_DAY;
  return CivilTime{std::chrono::minutes{secondOfDay / SECONDS_PER_MINUTE}};
}
}
