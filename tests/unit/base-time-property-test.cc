#include "property-generators.hxx"
#include "property.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <nacar/test/fixed-zone.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::test_support::boundedDurationMs;
using nacar::test_support::firstSupportedMs;
using nacar::test_support::lastSupportedMs;
using nacar::test_support::MAX_YEAR;
using nacar::test_support::PropertySpec;
using nacar::test_support::Random;
using nacar::test_support::randomCivilDate;
using nacar::test_support::supportedInstant;

constexpr auto DAY_NUMBER_SEED = std::uint64_t{20261321};
constexpr auto INSTANT_SEED = std::uint64_t{20261322};
constexpr auto FIXED_ZONE_SEED = std::uint64_t{20261323};
constexpr auto NEW_YORK_SEED = std::uint64_t{20261324};
constexpr auto ZONE_NAME = std::string_view{"America/New_York"};
constexpr auto SECONDS_PER_DAY = std::int64_t{86400};
constexpr auto MS_PER_SECOND = std::int64_t{1000};
constexpr auto SECONDS_PER_MINUTE = std::int64_t{60};
constexpr auto MINUTES_PER_DAY = std::int64_t{1440};
constexpr auto MINUTES_OF_DST_HOURS = std::int64_t{300};
constexpr auto EPOCH_YEAR = std::int64_t{1970};
constexpr auto ZONE_FIRST_YEAR = 1970;
constexpr auto ZONE_LAST_YEAR = 2100;
constexpr auto ZONE_YEARS = std::size_t{ZONE_LAST_YEAR - ZONE_FIRST_YEAR + 1};
constexpr auto MAX_OFFSET_MINUTES = std::int64_t{1439};

std::int64_t dayNumberOf(nacar::CivilDate date)
{
  return static_cast<std::int64_t>(
      std::chrono::sys_days{date}.time_since_epoch().count());
}

std::int64_t secondsOfTime(nacar::CivilTime time)
{
  return static_cast<std::int64_t>(time.hours().count()) * 3600 +
         static_cast<std::int64_t>(time.minutes().count()) * SECONDS_PER_MINUTE;
}

nacar::CivilDate lastSupportedDate()
{
  return nacar::CivilDate{std::chrono::year{MAX_YEAR}, std::chrono::December,
                          std::chrono::day{31}};
}

bool isLeapYear(std::int64_t year)
{
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

std::int64_t daysBeforeYear(std::int64_t year)
{
  if (year == 0) {
    return 0;
  }
  const auto previous = year - 1;
  return 365 * year + previous / 4 - previous / 100 + previous / 400 + 1;
}

std::int64_t daysBeforeMonth(std::int64_t year, std::int64_t month)
{
  constexpr auto CUMULATIVE = std::to_array<std::int64_t>(
      {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334});
  const auto leapDay = isLeapYear(year) && month > 2 ? 1 : 0;
  return CUMULATIVE.at(static_cast<std::size_t>(month - 1)) + leapDay;
}

std::int64_t independentDayIndex(nacar::CivilDate date)
{
  const auto year = static_cast<std::int64_t>(static_cast<int>(date.year()));
  const auto month =
      static_cast<std::int64_t>(static_cast<unsigned>(date.month()));
  const auto day = static_cast<std::int64_t>(static_cast<unsigned>(date.day()));
  return daysBeforeYear(year) + daysBeforeMonth(year, month) + day - 1;
}

bool sameTime(nacar::CivilTime left, nacar::CivilTime right)
{
  return left.hours() == right.hours() && left.minutes() == right.minutes();
}

std::string describe(nacar::CivilDate date)
{
  const auto text = nacar::formatCivilDate(date);
  return text.has_value() ? *text : std::string{"an invalid date"};
}

std::optional<std::string> checkDayNumber(nacar::CivilDate date)
{
  const auto days = dayNumberOf(date);
  const auto back = nacar::CivilDate{
      std::chrono::sys_days{std::chrono::days{static_cast<int>(days)}}};
  if (back != date) {
    return "the day number " + std::to_string(days) +
           " must give back the date " + describe(date);
  }
  if (days != independentDayIndex(date) - daysBeforeYear(EPOCH_YEAR)) {
    return "the day number of " + describe(date) +
           " must match the independent Gregorian count";
  }
  const auto text = nacar::formatCivilDate(date);
  if (!text.has_value()) {
    return "formatCivilDate must accept the supported date " + describe(date);
  }
  const auto parsed = nacar::parseCivilDate(*text);
  if (!parsed.has_value() || *parsed != date) {
    return "parseCivilDate must read back " + *text;
  }
  if (date != lastSupportedDate()) {
    const auto next = nacar::nextDay(date);
    if (dayNumberOf(next) != days + 1) {
      return "nextDay of " + describe(date) + " must be the following day";
    }
  }
  return std::nullopt;
}

struct InstantCase
{
  nacar::Instant base;
  nacar::Duration step;
};

InstantCase randomInstantCase(Random& random)
{
  const auto base = supportedInstant(random);
  if (random.below(2) == 0) {
    return InstantCase{.base = base,
                       .step = nacar::Duration{boundedDurationMs(random)}};
  }
  const auto boundary =
      random.below(2) == 0 ? firstSupportedMs() : lastSupportedMs() + 1;
  const auto target = boundary + static_cast<std::int64_t>(random.below(5)) - 2;
  return InstantCase{.base = base,
                     .step = nacar::Duration{target - nacar::epochMs(base)}};
}

std::optional<std::string> checkInstantStep(const InstantCase& input)
{
  const auto shifted = input.base + input.step;
  if ((shifted - input.step) != input.base) {
    return "instant plus and minus the same duration must give the instant "
           "back";
  }
  const auto epoch = nacar::epochMs(shifted);
  const auto inRange =
      epoch >= firstSupportedMs() && epoch <= lastSupportedMs();
  const auto text = nacar::formatInstant(shifted);
  if (!inRange) {
    if (text.has_value() ||
        !nacar::is(text.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE)) {
      return "formatInstant must report INSTANT_OUT_OF_RANGE for " +
             std::to_string(epoch) + " ms";
    }
    return std::nullopt;
  }
  if (!text.has_value()) {
    return "formatInstant must accept " + std::to_string(epoch) + " ms";
  }
  const auto parsed = nacar::parseInstant(*text);
  if (!parsed.has_value() || *parsed != shifted) {
    return "parseInstant must read back " + *text;
  }
  return std::nullopt;
}

struct FixedCase
{
  nacar::CivilDate date{};
  nacar::CivilTime time;
  std::chrono::minutes offset{};
};

FixedCase randomFixedCase(Random& random)
{
  const auto span = static_cast<std::size_t>(2 * MAX_OFFSET_MINUTES + 1);
  const auto offset =
      static_cast<std::int64_t>(random.below(span)) - MAX_OFFSET_MINUTES;
  const auto minute = static_cast<std::int64_t>(
      random.below(static_cast<std::size_t>(MINUTES_PER_DAY)));
  return FixedCase{.date = randomCivilDate(random),
                   .time = nacar::CivilTime{std::chrono::minutes{minute}},
                   .offset = std::chrono::minutes{offset}};
}

std::optional<std::string> checkFixedZone(const FixedCase& input)
{
  const auto zone = nacar::test::FixedZone{input.offset};
  const auto local =
      nacar::ToInstantInput{.date = input.date,
                            .time = input.time,
                            .ambiguity = nacar::Ambiguity::earliest};
  const auto result = zone.toInstant(local);
  const auto utc = dayNumberOf(input.date) * SECONDS_PER_DAY +
                   secondsOfTime(input.time) -
                   input.offset.count() * SECONDS_PER_MINUTE;
  const auto firstSecond = firstSupportedMs() / MS_PER_SECOND;
  const auto lastSecond = lastSupportedMs() / MS_PER_SECOND;
  if (utc < firstSecond || utc > lastSecond) {
    if (result.has_value() ||
        !nacar::is(result.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE)) {
      return "a FixedZone local time outside 0000 to 9999 UTC must report "
             "INSTANT_OUT_OF_RANGE for " +
             describe(input.date);
    }
    return std::nullopt;
  }
  if (!result.has_value() || nacar::epochMs(*result) != utc * MS_PER_SECOND) {
    return "FixedZone toInstant must subtract the offset for " +
           describe(input.date);
  }
  if (zone.dateOf(*result) != input.date ||
      !sameTime(zone.timeOf(*result), input.time)) {
    return "FixedZone dateOf and timeOf must give back the local time for " +
           describe(input.date);
  }
  return std::nullopt;
}

struct ZoneCase
{
  nacar::CivilDate date{};
  nacar::CivilTime time;
};

nacar::CivilDate zoneDate(Random& random)
{
  const auto year = std::chrono::year{
      static_cast<int>(random.below(ZONE_YEARS)) + ZONE_FIRST_YEAR};
  if (random.below(2) == 0) {
    const auto march = std::chrono::year_month_weekday{
        year / std::chrono::March / std::chrono::Sunday[2]};
    const auto november = std::chrono::year_month_weekday{
        year / std::chrono::November / std::chrono::Sunday[1]};
    const auto anchor = random.below(2) == 0 ? std::chrono::sys_days{march}
                                             : std::chrono::sys_days{november};
    const auto jitter = static_cast<int>(random.below(3)) - 1;
    return nacar::CivilDate{anchor + std::chrono::days{jitter}};
  }
  const auto month =
      std::chrono::month{static_cast<unsigned>(1 + random.below(12))};
  const auto day =
      std::chrono::day{static_cast<unsigned>(1 + random.below(28))};
  return nacar::CivilDate{year, month, day};
}

ZoneCase randomZoneCase(Random& random)
{
  const auto minute =
      random.below(2) == 0
          ? static_cast<std::int64_t>(
                random.below(static_cast<std::size_t>(MINUTES_OF_DST_HOURS)))
          : static_cast<std::int64_t>(
                random.below(static_cast<std::size_t>(MINUTES_PER_DAY)));
  return ZoneCase{.date = zoneDate(random),
                  .time = nacar::CivilTime{std::chrono::minutes{minute}}};
}

nacar::Instant instantAtSeconds(std::int64_t seconds)
{
  return nacar::instantFromEpochMs(seconds * MS_PER_SECOND);
}

std::optional<std::string> checkNewYork(const ZoneCase& input)
{
  const auto zone = nacar::findTimeZone(ZONE_NAME);
  if (!zone.has_value()) {
    return "America/New_York must resolve in the bundled tzdata";
  }
  const auto& tz = **zone;
  const auto localSeconds =
      dayNumberOf(input.date) * SECONDS_PER_DAY + secondsOfTime(input.time);
  auto candidates = std::vector<std::int64_t>{};
  for (const auto probe :
       {localSeconds - SECONDS_PER_DAY, localSeconds + SECONDS_PER_DAY}) {
    const auto offset = tz.offsetAt(instantAtSeconds(probe)).count();
    const auto utc = localSeconds - offset * SECONDS_PER_MINUTE;
    const auto consistent =
        tz.offsetAt(instantAtSeconds(utc)).count() == offset;
    const auto seen = std::ranges::find(candidates, utc) != candidates.end();
    if (consistent && !seen) {
      candidates.push_back(utc);
    }
  }
  std::ranges::sort(candidates);

  const auto policies = std::to_array<nacar::Ambiguity>(
      {nacar::Ambiguity::earliest, nacar::Ambiguity::latest,
       nacar::Ambiguity::reject});
  for (const auto policy : policies) {
    const auto result =
        tz.toInstant(nacar::ToInstantInput{.date = input.date,
                                           .time = input.time,
                                           .ambiguity = policy});
    if (candidates.empty()) {
      if (result.has_value() ||
          !nacar::is(result.error(),
                     nacar::time_errors::NONEXISTENT_LOCAL_TIME)) {
        return "a local time skipped by a gap must report "
               "NONEXISTENT_LOCAL_TIME "
               "under every policy: " +
               describe(input.date);
      }
      continue;
    }
    if (candidates.size() == 2 && policy == nacar::Ambiguity::reject) {
      if (result.has_value() ||
          !nacar::is(result.error(),
                     nacar::time_errors::AMBIGUOUS_LOCAL_TIME)) {
        return "reject must report AMBIGUOUS_LOCAL_TIME for a repeated local "
               "time: " +
               describe(input.date);
      }
      continue;
    }
    const auto expected = policy == nacar::Ambiguity::latest
                              ? candidates.back()
                              : candidates.front();
    if (!result.has_value() ||
        nacar::epochMs(*result) != expected * MS_PER_SECOND) {
      return "the policy must pick the instant it names for " +
             describe(input.date);
    }
    if (tz.dateOf(*result) != input.date ||
        !sameTime(tz.timeOf(*result), input.time)) {
      return "a local time that resolves must give back the same local time: " +
             describe(input.date);
    }
  }
  return std::nullopt;
}
}

TEST_CASE(
    "CivilDate day numbers round trip and match an independent count over "
    "0000 to 9999")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "civil date day number",
                   .seed = DAY_NUMBER_SEED,
                   .generate = randomCivilDate,
                   .check = checkDayNumber});
}

TEST_CASE("Instant plus and minus a duration is the identity and formatInstant "
          "reports the supported range exactly")
{
  nacar::test_support::checkProperty(PropertySpec{.name = "instant duration",
                                                  .seed = INSTANT_SEED,
                                                  .generate = randomInstantCase,
                                                  .check = checkInstantStep});
}

TEST_CASE("a FixedZone local time round trips through an instant or reports "
          "the range")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "fixed zone round trip",
                   .seed = FIXED_ZONE_SEED,
                   .generate = randomFixedCase,
                   .check = checkFixedZone});
}

TEST_CASE("America/New_York local times round trip except in a gap, which "
          "reports NONEXISTENT_LOCAL_TIME under every policy")
{
  nacar::test_support::checkProperty(PropertySpec{.name = "new york local time",
                                                  .seed = NEW_YORK_SEED,
                                                  .generate = randomZoneCase,
                                                  .check = checkNewYork});
}
