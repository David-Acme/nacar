#include "base/time/packed-tzdata.hxx"
#include "base/time/tz-source.hxx"
#include "base/time/tzif-time-zone.hxx"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <span>

namespace
{
constexpr std::size_t ZONE_FIELD = 0;
constexpr std::size_t AMBIGUITY_FIELD = 2;
constexpr std::size_t YEAR_FIELD = 3;
constexpr std::size_t MONTH_FIELD = 5;
constexpr std::size_t DAY_FIELD = 6;
constexpr std::size_t MINUTE_FIELD = 7;
constexpr std::uint32_t BYTE_BITS = 8;
constexpr std::uint32_t AMBIGUITY_COUNT = 3;
constexpr std::uint32_t YEAR_SPAN = 12000;
constexpr int YEAR_FLOOR = -1000;
constexpr std::uint32_t MONTH_SPAN = 16;
constexpr std::uint32_t DAY_SPAN = 40;
constexpr std::uint32_t MINUTE_SPAN = 1500;
constexpr int MINUTE_FLOOR = -30;
constexpr int FIRST_YEAR = 0;
constexpr int LAST_YEAR = 9999;
constexpr int HOURS_PER_DAY = 24;
constexpr std::int64_t MILLIS_PER_SECOND = 1000;

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

std::uint32_t byteAt(std::span<const std::uint8_t> bytes, std::size_t index)
{
  return index < bytes.size() ? std::uint32_t{bytes[index]} : std::uint32_t{0};
}

std::uint32_t wordAt(std::span<const std::uint8_t> bytes, std::size_t index)
{
  return (byteAt(bytes, index) << BYTE_BITS) | byteAt(bytes, index + 1);
}

nacar::ToInstantInput inputFrom(std::span<const std::uint8_t> bytes)
{
  const auto year =
      static_cast<int>(wordAt(bytes, YEAR_FIELD) % YEAR_SPAN) + YEAR_FLOOR;
  const auto minute =
      static_cast<int>(wordAt(bytes, MINUTE_FIELD) % MINUTE_SPAN) +
      MINUTE_FLOOR;
  return nacar::ToInstantInput{
      .date = nacar::CivilDate{std::chrono::year{year},
                               std::chrono::month{byteAt(bytes, MONTH_FIELD) %
                                                  MONTH_SPAN},
                               std::chrono::day{byteAt(bytes, DAY_FIELD) %
                                                DAY_SPAN}},
      .time = nacar::CivilTime{std::chrono::minutes{minute}},
      .ambiguity = static_cast<nacar::Ambiguity>(
          byteAt(bytes, AMBIGUITY_FIELD) % AMBIGUITY_COUNT)};
}

nacar::ToInstantInput withAmbiguity(nacar::ToInstantInput input,
                                    nacar::Ambiguity ambiguity)
{
  input.ambiguity = ambiguity;
  return input;
}

bool isDateValid(const nacar::CivilDate& date)
{
  return date.ok() && date.year() >= std::chrono::year{FIRST_YEAR} &&
         date.year() <= std::chrono::year{LAST_YEAR};
}

bool isTimeValid(const nacar::CivilTime& time)
{
  return !time.is_negative() &&
         time.hours() < std::chrono::hours{HOURS_PER_DAY};
}

std::int64_t localSecondsOf(const nacar::ToInstantInput& input)
{
  const auto midnight = std::chrono::duration_cast<std::chrono::seconds>(
      std::chrono::sys_days{input.date}.time_since_epoch());
  return midnight.count() + std::chrono::duration_cast<std::chrono::seconds>(
                                input.time.hours() + input.time.minutes())
                                .count();
}

void requireInputErrors(bool dateValid, bool timeValid,
                        const nacar::Error& error)
{
  const auto dateError = nacar::is(error, nacar::time_errors::INVALID_DATE);
  const auto timeError = nacar::is(error, nacar::time_errors::INVALID_TIME);
  if (dateValid && timeValid) {
    require(!dateError && !timeError);
  }
  else if (dateValid) {
    require(timeError);
  }
  else if (timeValid) {
    require(dateError);
  }
  else {
    require(dateError || timeError);
  }
}

void requireRuleError(const nacar::Error& error, nacar::Ambiguity ambiguity)
{
  if (nacar::is(error, nacar::time_errors::AMBIGUOUS_LOCAL_TIME)) {
    require(ambiguity == nacar::Ambiguity::reject);
    return;
  }
  require(nacar::is(error, nacar::time_errors::NONEXISTENT_LOCAL_TIME) ||
          nacar::is(error, nacar::time_errors::INSTANT_OUT_OF_RANGE));
}

void requireLocalRoundTrip(const nacar::TimeZone& zone,
                           const nacar::ToInstantInput& input,
                           nacar::Instant instant)
{
  require(zone.dateOf(instant) == input.date);
  const auto local = zone.timeOf(instant);
  require(local.hours() == input.time.hours() &&
          local.minutes() == input.time.minutes());
  const auto offsetSeconds =
      localSecondsOf(input) - nacar::epochMs(instant) / MILLIS_PER_SECOND;
  require(zone.offsetAt(instant) ==
          std::chrono::duration_cast<std::chrono::minutes>(
              std::chrono::seconds{offsetSeconds}));
}

void requireResult(const nacar::TimeZone& zone,
                   const nacar::ToInstantInput& input,
                   const nacar::Result<nacar::Instant>& result)
{
  const auto dateValid = isDateValid(input.date);
  const auto timeValid = isTimeValid(input.time);
  if (!result) {
    requireInputErrors(dateValid, timeValid, result.error());
    if (dateValid && timeValid) {
      requireRuleError(result.error(), input.ambiguity);
    }
    return;
  }
  require(dateValid && timeValid);
  requireLocalRoundTrip(zone, input, *result);
}

bool isGap(const nacar::Result<nacar::Instant>& result)
{
  return !result &&
         nacar::is(result.error(), nacar::time_errors::NONEXISTENT_LOCAL_TIME);
}

bool isRepeat(const nacar::Result<nacar::Instant>& result)
{
  return !result &&
         nacar::is(result.error(), nacar::time_errors::AMBIGUOUS_LOCAL_TIME);
}

void requirePolicies(const nacar::Result<nacar::Instant>& earliest,
                     const nacar::Result<nacar::Instant>& latest,
                     const nacar::Result<nacar::Instant>& reject)
{
  require(isGap(earliest) == isGap(latest) && isGap(latest) == isGap(reject));
  if (reject.has_value()) {
    require(earliest.has_value() && latest.has_value());
    require(*earliest == *reject && *latest == *reject);
  }
  if (isRepeat(reject) && earliest.has_value() && latest.has_value()) {
    require(nacar::epochMs(*earliest) < nacar::epochMs(*latest));
  }
}

void checkToInstant(const nacar::TimeZone& zone,
                    const nacar::ToInstantInput& input)
{
  const auto earliest =
      zone.toInstant(withAmbiguity(input, nacar::Ambiguity::earliest));
  const auto latest =
      zone.toInstant(withAmbiguity(input, nacar::Ambiguity::latest));
  const auto reject =
      zone.toInstant(withAmbiguity(input, nacar::Ambiguity::reject));
  requireResult(zone, withAmbiguity(input, nacar::Ambiguity::earliest),
                earliest);
  requireResult(zone, withAmbiguity(input, nacar::Ambiguity::latest), latest);
  requireResult(zone, withAmbiguity(input, nacar::Ambiguity::reject), reject);
  requirePolicies(earliest, latest, reject);
  requireResult(zone, input, zone.toInstant(input));
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::span<const std::uint8_t>{data, size};
  static const auto tzdata =
      nacar::tz_detail::parsePackedTzdata(nacar::tz_detail::bundledTzdata());
  require(tzdata.has_value() && !tzdata->zones.empty());
  const auto& entry =
      tzdata->zones[static_cast<std::size_t>(wordAt(bytes, ZONE_FIELD)) %
                    tzdata->zones.size()];
  const auto blob = nacar::tz_detail::findZone(*tzdata, entry.name);
  require(blob.has_value());
  const auto zone = nacar::tz_detail::TzifTimeZone::create(entry.name, *blob);
  require(zone.has_value());
  checkToInstant(**zone, inputFrom(bytes));
  return 0;
}
