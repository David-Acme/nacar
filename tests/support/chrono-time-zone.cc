#include "chrono-time-zone.hxx"

#include "base/time/zone-fields.hxx"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>

namespace nacar::test_support
{
namespace
{
std::chrono::local_seconds localTime(std::int64_t seconds)
{
  return std::chrono::local_seconds{std::chrono::seconds{seconds}};
}

std::chrono::sys_seconds sysTime(std::int64_t seconds)
{
  return std::chrono::sys_seconds{std::chrono::seconds{seconds}};
}

std::int64_t clampToSupported(std::int64_t seconds)
{
  return std::clamp(seconds, zone_fields::FIRST_SUPPORTED_SECOND,
                    zone_fields::LAST_SUPPORTED_SECOND);
}

Result<std::int64_t> offsetFor(const std::chrono::local_info& info,
                               Ambiguity ambiguity)
{
  if (info.result == std::chrono::local_info::nonexistent) {
    return fail(time_errors::NONEXISTENT_LOCAL_TIME);
  }
  if (info.result == std::chrono::local_info::unique) {
    return info.first.offset.count();
  }
  if (ambiguity == Ambiguity::reject) {
    return fail(time_errors::AMBIGUOUS_LOCAL_TIME);
  }
  if (ambiguity == Ambiguity::latest) {
    return info.second.offset.count();
  }
  return info.first.offset.count();
}
}

ChronoTimeZone::ChronoTimeZone(std::string name,
                               const std::chrono::time_zone& zone)
    : name_{std::move(name)}, zone_{zone}
{
}

std::string_view ChronoTimeZone::name() const
{
  return name_;
}

Result<Instant> ChronoTimeZone::toInstant(const ToInstantInput& input) const
{
  const auto local = zone_fields::localSecondsOf(input.date, input.time);
  if (!local) {
    return tl::unexpected<Error>{local.error()};
  }
  const auto offset =
      offsetFor(zone_.get_info(localTime(*local)), input.ambiguity);
  if (!offset) {
    return tl::unexpected<Error>{offset.error()};
  }
  return zone_fields::instantOfSeconds(*local - *offset);
}

Result<Instant> ChronoTimeZone::startOfDay(CivilDate date) const
{
  const auto local = zone_fields::localSecondsOf(date, CivilTime{});
  if (!local) {
    return tl::unexpected<Error>{local.error()};
  }
  const auto info = zone_.get_info(localTime(*local));
  if (info.result == std::chrono::local_info::nonexistent) {
    return zone_fields::instantOfSeconds(
        info.second.begin.time_since_epoch().count());
  }
  return zone_fields::instantOfSeconds(*local - info.first.offset.count());
}

CivilDate ChronoTimeZone::dateOf(Instant instant) const
{
  return zone_fields::civilDateOf(localSecondsAt(instant));
}

CivilTime ChronoTimeZone::timeOf(Instant instant) const
{
  return zone_fields::civilTimeOf(localSecondsAt(instant));
}

std::chrono::minutes ChronoTimeZone::offsetAt(Instant instant) const
{
  return std::chrono::duration_cast<std::chrono::minutes>(
      offsetSecondsAt(zone_fields::wholeSecondsOf(instant)));
}

std::int64_t ChronoTimeZone::localSecondsAt(Instant instant) const
{
  const auto utc = zone_fields::wholeSecondsOf(instant);
  return utc + offsetSecondsAt(utc).count();
}

std::chrono::seconds
ChronoTimeZone::offsetSecondsAt(std::int64_t utcSeconds) const
{
  return zone_.get_info(sysTime(clampToSupported(utcSeconds))).offset;
}
}
