#include "base/time/posix-tz.hxx"
#include "base/time/tzif-time-zone.hxx"
#include "base/time/tzif.hxx"
#include "base/time/zone-fields.hxx"
#include "property.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>

namespace
{
using nacar::Ambiguity;
using nacar::CivilDate;
using nacar::CivilTime;
using nacar::Instant;
using nacar::Result;
using nacar::ToInstantInput;
using nacar::test_support::PropertySpec;
using nacar::tz_detail::DateForm;
using nacar::tz_detail::parsePosixTz;
using nacar::tz_detail::PosixTzRule;
using nacar::tz_detail::Transition;
using nacar::tz_detail::TransitionDate;
using nacar::tz_detail::TzifTimeZone;
using nacar::tz_detail::ZoneOffset;
using Random = nacar::test::SeededRandom;

namespace legacy
{
constexpr std::int32_t WINDOW_YEARS_BEFORE = 4;
constexpr std::int32_t WINDOW_YEARS_AFTER = 2;
constexpr std::int32_t CYCLE_YEARS = 400;
constexpr std::int32_t FIRST_LEAP_SHIFTED_DAY = 60;
constexpr std::int64_t SECONDS_PER_DAY = 86400;
constexpr std::int64_t DAYS_PER_WEEK = 7;
constexpr std::int64_t DAYS_PER_CYCLE = 146097;
constexpr std::int64_t SECONDS_PER_CYCLE = DAYS_PER_CYCLE * SECONDS_PER_DAY;
constexpr std::int64_t RULE_SPREAD_SECONDS = 10 * SECONDS_PER_DAY;

std::int64_t wrapToCycle(std::int64_t utcSeconds)
{
  const auto remainder = utcSeconds % SECONDS_PER_CYCLE;
  return remainder < 0 ? remainder + SECONDS_PER_CYCLE : remainder;
}

std::chrono::sys_days sysDaysOf(std::int64_t day)
{
  return std::chrono::sys_days{std::chrono::days{static_cast<int>(day)}};
}

std::int64_t epochDayOf(std::chrono::year_month_day date)
{
  return std::chrono::sys_days{date}.time_since_epoch().count();
}

std::int32_t yearOf(std::int64_t utcSeconds)
{
  const auto date =
      std::chrono::year_month_day{sysDaysOf(utcSeconds / SECONDS_PER_DAY)};
  return static_cast<std::int32_t>(static_cast<int>(date.year()));
}

bool isLeapYear(std::int32_t year)
{
  return (std::chrono::year{year} / std::chrono::February /
          std::chrono::day{29u})
      .ok();
}

std::int64_t monthWeekDayDay(const TransitionDate& date, std::int32_t year)
{
  const auto yearMonth = std::chrono::year{year} /
                         std::chrono::month{static_cast<unsigned>(date.month)};
  const auto first = epochDayOf(yearMonth / std::chrono::day{1u});
  const auto next =
      epochDayOf((yearMonth + std::chrono::months{1}) / std::chrono::day{1u});
  const auto firstWeekday = static_cast<std::int64_t>(
      std::chrono::weekday{sysDaysOf(first)}.c_encoding());
  const auto offset =
      (date.weekday - firstWeekday + DAYS_PER_WEEK) % DAYS_PER_WEEK;
  const auto day = first + offset + (date.week - 1) * DAYS_PER_WEEK;
  return day >= next ? day - DAYS_PER_WEEK : day;
}

std::int64_t transitionDay(const TransitionDate& date, std::int32_t year)
{
  if (date.form == DateForm::monthWeekDay) {
    return monthWeekDayDay(date, year);
  }
  const auto january1 = epochDayOf(std::chrono::year{year} /
                                   std::chrono::January / std::chrono::day{1u});
  if (date.form == DateForm::julianZeroBased) {
    return january1 + date.dayNumber;
  }
  const auto leapShift =
      isLeapYear(year) && date.dayNumber >= FIRST_LEAP_SHIFTED_DAY ? 1 : 0;
  return january1 + date.dayNumber - 1 + leapShift;
}

struct InstantOfSpec
{
  const Transition& transition;
  std::int32_t year;
  std::int32_t utcOffsetSeconds;
};

std::int64_t instantOf(InstantOfSpec spec)
{
  return transitionDay(spec.transition.date, spec.year) * SECONDS_PER_DAY +
         spec.transition.localSeconds - spec.utcOffsetSeconds;
}

ZoneOffset stateAt(const PosixTzRule& rule, std::int64_t utcSeconds)
{
  if (!rule.dst) {
    return {.utcOffsetSeconds = rule.standardUtcOffsetSeconds, .isDst = false};
  }
  const auto& dst = *rule.dst;
  const auto year = yearOf(utcSeconds);
  auto lastStart = std::numeric_limits<std::int64_t>::min();
  auto lastEnd = std::numeric_limits<std::int64_t>::min();
  for (auto candidate = year - WINDOW_YEARS_BEFORE;
       candidate <= year + WINDOW_YEARS_AFTER; ++candidate) {
    const auto start = instantOf(
        InstantOfSpec{.transition = dst.start,
                      .year = candidate,
                      .utcOffsetSeconds = rule.standardUtcOffsetSeconds});
    const auto end =
        instantOf(InstantOfSpec{.transition = dst.end,
                                .year = candidate,
                                .utcOffsetSeconds = dst.dstUtcOffsetSeconds});
    if (start <= utcSeconds) {
      lastStart = start;
    }
    if (end <= utcSeconds) {
      lastEnd = end;
    }
  }
  if (lastEnd <= lastStart) {
    return {.utcOffsetSeconds = dst.dstUtcOffsetSeconds, .isDst = true};
  }
  return {.utcOffsetSeconds = rule.standardUtcOffsetSeconds, .isDst = false};
}

ZoneOffset offsetAt(const PosixTzRule& rule, std::int64_t utcSeconds)
{
  return stateAt(rule, wrapToCycle(utcSeconds));
}

std::optional<std::int64_t> nextTransition(const PosixTzRule& rule,
                                           std::int64_t utcSeconds)
{
  if (!rule.dst ||
      rule.dst->dstUtcOffsetSeconds == rule.standardUtcOffsetSeconds) {
    return std::nullopt;
  }
  const auto& dst = *rule.dst;
  const auto cycle = wrapToCycle(utcSeconds);
  const auto current = stateAt(rule, cycle).utcOffsetSeconds;
  const auto firstYear = yearOf(cycle) - 1;
  auto next = std::optional<std::int64_t>{};
  const auto consider = [&](std::int64_t instant) {
    if (!next && instant > cycle &&
        stateAt(rule, instant).utcOffsetSeconds != current) {
      next = instant;
    }
  };
  for (auto candidate = firstYear; candidate <= firstYear + CYCLE_YEARS + 1;
       ++candidate) {
    const auto yearStart =
        epochDayOf(std::chrono::year{candidate} / std::chrono::January /
                   std::chrono::day{1u}) *
            SECONDS_PER_DAY -
        RULE_SPREAD_SECONDS;
    if (next && yearStart > *next) {
      break;
    }
    consider(instantOf(
        InstantOfSpec{.transition = dst.start,
                      .year = candidate,
                      .utcOffsetSeconds = rule.standardUtcOffsetSeconds}));
    consider(
        instantOf(InstantOfSpec{.transition = dst.end,
                                .year = candidate,
                                .utcOffsetSeconds = dst.dstUtcOffsetSeconds}));
  }
  if (!next) {
    return std::nullopt;
  }
  const auto delta = *next - cycle;
  if (utcSeconds > std::numeric_limits<std::int64_t>::max() - delta) {
    return std::nullopt;
  }
  return utcSeconds + delta;
}

struct Period
{
  std::int64_t offset = 0;
  std::optional<std::int64_t> end;
};

Period periodOf(const PosixTzRule& rule, std::int64_t utcSeconds)
{
  return Period{.offset = legacy::offsetAt(rule, utcSeconds).utcOffsetSeconds,
                .end = legacy::nextTransition(rule, utcSeconds)};
}

std::int64_t clampToSupported(std::int64_t utcSeconds)
{
  return std::clamp(utcSeconds, nacar::zone_fields::FIRST_SUPPORTED_SECOND,
                    nacar::zone_fields::LAST_SUPPORTED_SECOND);
}

std::int64_t offsetSecondsAt(const PosixTzRule& rule, std::int64_t utcSeconds)
{
  return legacy::offsetAt(rule, clampToSupported(utcSeconds)).utcOffsetSeconds;
}

struct Candidate
{
  std::int64_t instant = 0;
  std::int64_t offset = 0;
};

struct Resolution
{
  std::size_t count = 0;
  Candidate first;
  Candidate second;
  std::int64_t gap = 0;
};

void record(Resolution& resolution, const Candidate& candidate)
{
  if (resolution.count == 0) {
    resolution.first = candidate;
  }
  else if (resolution.count == 1) {
    resolution.second = candidate;
  }
  resolution.count = std::min(resolution.count + 1, std::size_t{2});
}

Resolution resolveLocal(const PosixTzRule& rule, std::int64_t localSeconds)
{
  const auto high = localSeconds + nacar::tz_detail::MAX_UTC_OFFSET_SECONDS;
  auto start = localSeconds - nacar::tz_detail::MAX_UTC_OFFSET_SECONDS;
  auto period = periodOf(rule, start);
  auto resolution = Resolution{};
  auto gapFound = false;
  while (true) {
    const auto candidate = localSeconds - period.offset;
    if (candidate >= start && (!period.end || candidate < *period.end)) {
      record(resolution,
             Candidate{.instant = candidate, .offset = period.offset});
    }
    else if (candidate < start && !gapFound) {
      resolution.gap = start;
      gapFound = true;
    }
    if (!period.end || *period.end > high) {
      return resolution;
    }
    start = *period.end;
    period = periodOf(rule, start);
  }
}

nacar::Result<std::int64_t> offsetFor(const Resolution& resolution,
                                      Ambiguity ambiguity)
{
  if (resolution.count == 0) {
    return nacar::fail(nacar::time_errors::NONEXISTENT_LOCAL_TIME);
  }
  if (resolution.count == 1) {
    return resolution.first.offset;
  }
  if (ambiguity == Ambiguity::reject) {
    return nacar::fail(nacar::time_errors::AMBIGUOUS_LOCAL_TIME);
  }
  if (ambiguity == Ambiguity::latest) {
    return resolution.second.offset;
  }
  return resolution.first.offset;
}

struct InstantForSpec
{
  const Resolution& resolution;
  std::int64_t localSeconds;
  Ambiguity ambiguity;
};

Result<Instant> instantFor(InstantForSpec spec)
{
  const auto offset = offsetFor(spec.resolution, spec.ambiguity);
  if (!offset) {
    return tl::unexpected<nacar::Error>{offset.error()};
  }
  return nacar::zone_fields::instantOfSeconds(spec.localSeconds - *offset);
}

Result<Instant> startOfDay(const PosixTzRule& rule, CivilDate date)
{
  const auto local = nacar::zone_fields::localSecondsOf(date, CivilTime{});
  if (!local) {
    return tl::unexpected<nacar::Error>{local.error()};
  }
  const auto resolution = resolveLocal(rule, *local);
  if (resolution.count == 0) {
    return nacar::zone_fields::instantOfSeconds(resolution.gap);
  }
  return nacar::zone_fields::instantOfSeconds(*local - resolution.first.offset);
}

CivilDate dateOf(const PosixTzRule& rule, Instant instant)
{
  const auto utc = nacar::zone_fields::wholeSecondsOf(instant);
  return nacar::zone_fields::civilDateOf(utc + offsetSecondsAt(rule, utc));
}

CivilTime timeOf(const PosixTzRule& rule, Instant instant)
{
  const auto utc = nacar::zone_fields::wholeSecondsOf(instant);
  return nacar::zone_fields::civilTimeOf(utc + offsetSecondsAt(rule, utc));
}
}

constexpr std::array<std::string_view, 94> SYSTEM_FOOTERS = {
    "<+00>0",
    "<+00>0<+02>-2,M3.5.0/1,M10.5.0/3",
    "<+01>-1",
    "<+02>-2",
    "<+0330>-3:30",
    "<+03>-3",
    "<+0430>-4:30",
    "<+04>-4",
    "<+0530>-5:30",
    "<+0545>-5:45",
    "<+05>-5",
    "<+0630>-6:30",
    "<+06>-6",
    "<+07>-7",
    "<+0845>-8:45",
    "<+08>-8",
    "<+09>-9",
    "<+1030>-10:30<+11>-11,M10.1.0,M4.1.0",
    "<+10>-10",
    "<+11>-11",
    "<+11>-11<+12>,M10.1.0,M4.1.0/3",
    "<+1245>-12:45<+1345>,M9.5.0/2:45,M4.1.0/3:45",
    "<+12>-12",
    "<+13>-13",
    "<+14>-14",
    "<-00>0",
    "<-01>1",
    "<-01>1<+00>,M3.5.0/0,M10.5.0/1",
    "<-02>2",
    "<-02>2<-01>,M3.5.0/-1,M10.5.0/0",
    "<-03>3",
    "<-03>3<-02>,M3.2.0,M11.1.0",
    "<-04>4",
    "<-04>4<-03>,M9.1.6/24,M4.1.6/24",
    "<-05>5",
    "<-06>6",
    "<-06>6<-05>,M9.1.6/22,M4.1.6/22",
    "<-07>7",
    "<-08>8",
    "<-0930>9:30",
    "<-09>9",
    "<-10>10",
    "<-11>11",
    "<-12>12",
    "ACST-9:30",
    "ACST-9:30ACDT,M10.1.0,M4.1.0/3",
    "AEST-10",
    "AEST-10AEDT,M10.1.0,M4.1.0/3",
    "AKST9AKDT,M3.2.0,M11.1.0",
    "AST4",
    "AST4ADT,M3.2.0,M11.1.0",
    "AWST-8",
    "CAT-2",
    "CET-1",
    "CET-1CEST,M3.5.0,M10.5.0/3",
    "CST-8",
    "CST5CDT,M3.2.0/0,M11.1.0/1",
    "CST6",
    "CST6CDT,M3.2.0,M11.1.0",
    "ChST-10",
    "EAT-3",
    "EET-2",
    "EET-2EEST,M3.4.4/50,M10.4.4/50",
    "EET-2EEST,M3.5.0/0,M10.5.0/0",
    "EET-2EEST,M3.5.0/3,M10.5.0/4",
    "EET-2EEST,M4.5.5/0,M10.5.4/24",
    "EST5",
    "EST5EDT,M3.2.0,M11.1.0",
    "GMT0",
    "GMT0BST,M3.5.0/1,M10.5.0",
    "HKT-8",
    "HST10",
    "HST10HDT,M3.2.0,M11.1.0",
    "IST-1GMT0,M10.5.0,M3.5.0/1",
    "IST-2IDT,M3.4.4/26,M10.5.0",
    "IST-5:30",
    "JST-9",
    "KST-9",
    "MSK-3",
    "MST7",
    "MST7MDT,M3.2.0,M11.1.0",
    "NST3:30NDT,M3.2.0,M11.1.0",
    "NZST-12NZDT,M9.5.0,M4.1.0/3",
    "PKT-5",
    "PST-8",
    "PST8PDT,M3.2.0,M11.1.0",
    "SAST-2",
    "SST11",
    "UTC0",
    "WAT-1",
    "WET0WEST,M3.5.0/1,M10.5.0",
    "WIB-7",
    "WIT-9",
    "WITA-8",
};

constexpr std::array<std::string_view, 6> EDGE_RULES = {
    "AAA-24:59:59BBB",
    "AAA-24:59:59BBB-24:59:59,J1/-167:59:59,J365/167:59:59",
    "AAA5BBB4,0/0,J365/25",
    "AAA-24:59:59BBB,J365/-167:59:59,J1/167:59:59",
    "AAA0BBB,J365/25,J365/27",
    "AAA0BBB,J1/-1,J300/2",
};

constexpr std::int64_t FIRST_CHAIN_SECOND = 0;
constexpr std::int64_t INSTANTS_PER_RULE = 8;
constexpr std::int64_t TRANSITIONS_PER_RULE = 3;
constexpr std::uint64_t RULE_SEED = 20261216;
constexpr std::int64_t MINUTE_SECONDS = 60;

std::int64_t floorDivide(std::int64_t value, std::int64_t divisor)
{
  const auto quotient = value / divisor;
  return value % divisor < 0 ? quotient - 1 : quotient;
}

ToInstantInput inputAt(std::int64_t localSeconds, Ambiguity ambiguity)
{
  const auto days = floorDivide(localSeconds, legacy::SECONDS_PER_DAY);
  const auto secondOfDay = localSeconds - days * legacy::SECONDS_PER_DAY;
  return ToInstantInput{.date = CivilDate{std::chrono::sys_days{
                            std::chrono::days{static_cast<int>(days)}}},
                        .time = CivilTime{std::chrono::minutes{secondOfDay /
                                                               MINUTE_SECONDS}},
                        .ambiguity = ambiguity};
}

std::string twoDigits(std::int64_t value)
{
  return std::to_string(value);
}

std::string clockText(std::int64_t seconds)
{
  const auto magnitude = seconds < 0 ? -seconds : seconds;
  auto text = std::string{seconds < 0 ? "-" : ""};
  text += twoDigits(magnitude / 3600);
  const auto minutes = (magnitude % 3600) / 60;
  const auto secondsPart = magnitude % 60;
  if (minutes != 0 || secondsPart != 0) {
    text += ":" + twoDigits(minutes);
  }
  if (secondsPart != 0) {
    text += ":" + twoDigits(secondsPart);
  }
  return text;
}

std::string dateText(const TransitionDate& date)
{
  if (date.form == DateForm::julianNoLeap) {
    return "J" + twoDigits(date.dayNumber);
  }
  if (date.form == DateForm::julianZeroBased) {
    return twoDigits(date.dayNumber);
  }
  return "M" + twoDigits(date.month) + "." + twoDigits(date.week) + "." +
         twoDigits(date.weekday);
}

std::string transitionText(const Transition& transition)
{
  return dateText(transition.date) + "/" + clockText(transition.localSeconds);
}

std::optional<std::string> compareInstant(const PosixTzRule& rule,
                                          std::int64_t seconds)
{
  const auto expected = legacy::offsetAt(rule, seconds);
  const auto actual = nacar::tz_detail::offsetAt(rule, seconds);
  if (expected.utcOffsetSeconds != actual.utcOffsetSeconds ||
      expected.isDst != actual.isDst) {
    return "offsetAt differs at " + std::to_string(seconds);
  }
  if (legacy::nextTransition(rule, seconds) !=
      nacar::tz_detail::nextTransition(rule, seconds)) {
    return "nextTransition differs at " + std::to_string(seconds);
  }
  return std::nullopt;
}

struct CompareZoneSpec
{
  const PosixTzRule& rule;
  const TzifTimeZone& zone;
  std::int64_t seconds;
};

std::optional<std::string> compareZone(CompareZoneSpec spec)
{
  const auto instant = nacar::zone_fields::instantOfSeconds(spec.seconds);
  if (!instant) {
    return std::nullopt;
  }
  if (legacy::dateOf(spec.rule, *instant) != spec.zone.dateOf(*instant)) {
    return "dateOf differs at " + std::to_string(spec.seconds);
  }
  const auto expectedTime = legacy::timeOf(spec.rule, *instant);
  const auto actualTime = spec.zone.timeOf(*instant);
  if (expectedTime.hours() != actualTime.hours() ||
      expectedTime.minutes() != actualTime.minutes()) {
    return "timeOf differs at " + std::to_string(spec.seconds);
  }
  const auto expectedOffset =
      std::chrono::duration_cast<std::chrono::minutes>(std::chrono::seconds{
          legacy::offsetSecondsAt(spec.rule, nacar::zone_fields::wholeSecondsOf(
                                                 *instant))});
  if (expectedOffset != spec.zone.offsetAt(*instant)) {
    return "offsetAt of the spec.zone differs at " +
           std::to_string(spec.seconds);
  }
  return std::nullopt;
}

struct CompareLocalSpec
{
  const PosixTzRule& rule;
  const TzifTimeZone& zone;
  std::int64_t localSeconds;
};

std::optional<std::string> compareLocal(CompareLocalSpec spec)
{
  const auto minute =
      floorDivide(spec.localSeconds, MINUTE_SECONDS) * MINUTE_SECONDS;
  const auto resolution = legacy::resolveLocal(spec.rule, minute);
  for (const auto ambiguity :
       {Ambiguity::earliest, Ambiguity::latest, Ambiguity::reject}) {
    const auto input = inputAt(minute, ambiguity);
    if (legacy::instantFor(legacy::InstantForSpec{.resolution = resolution,
                                                  .localSeconds = minute,
                                                  .ambiguity = ambiguity}) !=
        spec.zone.toInstant(input)) {
      return "toInstant differs at local " + std::to_string(minute);
    }
  }
  const auto day = inputAt(minute, Ambiguity::earliest).date;
  if (legacy::startOfDay(spec.rule, day) != spec.zone.startOfDay(day)) {
    return "startOfDay differs at local " + std::to_string(minute);
  }
  return std::nullopt;
}

struct CompareTransitionSpec
{
  const PosixTzRule& rule;
  const TzifTimeZone& zone;
  std::int64_t transition;
};

std::optional<std::string> compareTransition(CompareTransitionSpec spec)
{
  for (const auto delta :
       {std::int64_t{-1}, std::int64_t{0}, std::int64_t{1}}) {
    const auto seconds = spec.transition + delta;
    if (auto detail = compareInstant(spec.rule, seconds)) {
      return detail;
    }
    if (auto detail = compareZone(CompareZoneSpec{.rule = spec.rule,
                                                  .zone = spec.zone,
                                                  .seconds = seconds})) {
      return detail;
    }
  }
  const auto before =
      legacy::offsetAt(spec.rule, spec.transition - 1).utcOffsetSeconds;
  const auto after =
      legacy::offsetAt(spec.rule, spec.transition).utcOffsetSeconds;
  if (auto detail = compareLocal(
          CompareLocalSpec{.rule = spec.rule,
                           .zone = spec.zone,
                           .localSeconds = spec.transition + before})) {
    return detail;
  }
  return compareLocal(
      CompareLocalSpec{.rule = spec.rule,
                       .zone = spec.zone,
                       .localSeconds = spec.transition + after});
}

std::optional<std::string> compareEveryTransition(std::string_view text)
{
  const auto parsed = parsePosixTz(text);
  if (!parsed) {
    return "the rule does not parse: " + std::string{text};
  }
  const auto zone = TzifTimeZone::createFromRule(std::string{text}, text);
  if (!zone) {
    return "the zone does not build: " + std::string{text};
  }
  const auto& rule = *parsed;
  const auto& tz = **zone;
  auto from = FIRST_CHAIN_SECOND;
  for (auto next = legacy::nextTransition(rule, from);
       next && *next <= legacy::SECONDS_PER_CYCLE;
       next = legacy::nextTransition(rule, *next)) {
    if (nacar::tz_detail::nextTransition(rule, from) !=
        legacy::nextTransition(rule, from)) {
      return "nextTransition differs from " + std::string{text};
    }
    if (auto detail =
            compareTransition(CompareTransitionSpec{.rule = rule,
                                                    .zone = tz,
                                                    .transition = *next})) {
      return *detail + " in " + std::string{text};
    }
    from = *next;
  }
  return std::nullopt;
}

struct RuleInput
{
  std::string text;
  std::uint64_t seed = 0;
};

std::int64_t pickClock(Random& random, std::int64_t maximum)
{
  switch (random.below(4)) {
    case 0:
      return random.between(-maximum, maximum);
    case 1:
      return random.between(-7200, 7200);
    case 2: {
      constexpr std::array<std::int64_t, 8> EDGE_VALUES = {-604799, 604799, 0,
                                                           7200,    -1,     1,
                                                           86399,   -86400};
      const auto value = EDGE_VALUES.at(random.below(EDGE_VALUES.size()));
      return value < -maximum || value > maximum ? 0 : value;
    }
    default:
      return random.between(-maximum, maximum);
  }
}

TransitionDate pickDate(Random& random)
{
  if (random.below(4) == 0) {
    constexpr std::array<std::string_view, 6> EDGE_TEXTS =
        {"J1", "J365", "0", "365", "M1.1.0", "M12.5.6"};
    const auto text = EDGE_TEXTS.at(random.below(EDGE_TEXTS.size()));
    if (text == "J1") {
      return {.form = DateForm::julianNoLeap,
              .dayNumber = 1,
              .month = 0,
              .week = 0,
              .weekday = 0};
    }
    if (text == "J365") {
      return {.form = DateForm::julianNoLeap,
              .dayNumber = 365,
              .month = 0,
              .week = 0,
              .weekday = 0};
    }
    if (text == "0") {
      return {.form = DateForm::julianZeroBased,
              .dayNumber = 0,
              .month = 0,
              .week = 0,
              .weekday = 0};
    }
    if (text == "365") {
      return {.form = DateForm::julianZeroBased,
              .dayNumber = 365,
              .month = 0,
              .week = 0,
              .weekday = 0};
    }
    if (text == "M1.1.0") {
      return {.form = DateForm::monthWeekDay,
              .dayNumber = 0,
              .month = 1,
              .week = 1,
              .weekday = 0};
    }
    return {.form = DateForm::monthWeekDay,
            .dayNumber = 0,
            .month = 12,
            .week = 5,
            .weekday = 6};
  }
  switch (random.below(3)) {
    case 0:
      return {.form = DateForm::julianNoLeap,
              .dayNumber = static_cast<std::int32_t>(random.between(1, 365)),
              .month = 0,
              .week = 0,
              .weekday = 0};
    case 1:
      return {.form = DateForm::julianZeroBased,
              .dayNumber = static_cast<std::int32_t>(random.between(0, 365)),
              .month = 0,
              .week = 0,
              .weekday = 0};
    default:
      return {.form = DateForm::monthWeekDay,
              .dayNumber = 0,
              .month = static_cast<std::int32_t>(random.between(1, 12)),
              .week = static_cast<std::int32_t>(random.between(1, 5)),
              .weekday = static_cast<std::int32_t>(random.between(0, 6))};
  }
}

Transition pickTransition(Random& random)
{
  return Transition{.date = pickDate(random),
                    .localSeconds =
                        static_cast<std::int32_t>(pickClock(random, 604799))};
}

RuleInput randomRule(Random& random)
{
  const auto standard = static_cast<std::int32_t>(pickClock(random, 89999));
  if (random.below(8) == 0) {
    return RuleInput{.text = std::string{"AAA"} + clockText(standard),
                     .seed = random.next()};
  }
  auto text = std::string{"AAA"} + clockText(standard) + "BBB";
  if (random.below(4) != 0) {
    text += clockText(static_cast<std::int32_t>(pickClock(random, 89999)));
  }
  if (random.below(5) != 0) {
    auto start = pickTransition(random);
    auto end = pickTransition(random);
    if (random.below(12) == 0) {
      end = start;
    }
    if (random.below(12) == 0) {
      start = Transition{.date = {.form = DateForm::julianZeroBased,
                                  .dayNumber = 0,
                                  .month = 0,
                                  .week = 0,
                                  .weekday = 0},
                         .localSeconds = 0};
      end = Transition{.date = {.form = DateForm::julianNoLeap,
                                .dayNumber = 365,
                                .month = 0,
                                .week = 0,
                                .weekday = 0},
                       .localSeconds = 25 * 3600};
    }
    text += "," + transitionText(start) + "," + transitionText(end);
  }
  return RuleInput{.text = text, .seed = random.next()};
}

std::optional<std::string> checkRule(const RuleInput& input)
{
  const auto parsed = parsePosixTz(input.text);
  if (!parsed) {
    return "the generated rule does not parse: " + input.text;
  }
  const auto zone = TzifTimeZone::createFromRule(input.text, input.text);
  if (!zone) {
    return "the generated zone does not build: " + input.text;
  }
  auto random = Random{input.seed};
  const auto& rule = *parsed;
  const auto& tz = **zone;
  for (auto sample = std::int64_t{0}; sample < INSTANTS_PER_RULE; ++sample) {
    const auto cyclic = random.between(0, legacy::SECONDS_PER_CYCLE - 1);
    if (auto detail = compareInstant(rule, cyclic)) {
      return *detail + " in " + input.text;
    }
    const auto wide = random.between(std::numeric_limits<std::int64_t>::min(),
                                     std::numeric_limits<std::int64_t>::max());
    if (auto detail = compareInstant(rule, wide)) {
      return *detail + " in " + input.text;
    }
    const auto supported =
        random.between(nacar::zone_fields::FIRST_SUPPORTED_SECOND,
                       nacar::zone_fields::LAST_SUPPORTED_SECOND);
    if (auto detail = compareZone(
            CompareZoneSpec{.rule = rule, .zone = tz, .seconds = supported})) {
      return *detail + " in " + input.text;
    }
    if (auto detail =
            compareLocal(CompareLocalSpec{.rule = rule,
                                          .zone = tz,
                                          .localSeconds = supported})) {
      return *detail + " in " + input.text;
    }
  }
  auto from = random.between(0, legacy::SECONDS_PER_CYCLE - 1);
  for (auto step = std::int64_t{0}; step < TRANSITIONS_PER_RULE; ++step) {
    const auto next = legacy::nextTransition(rule, from);
    if (!next) {
      break;
    }
    if (auto detail =
            compareTransition(CompareTransitionSpec{.rule = rule,
                                                    .zone = tz,
                                                    .transition = *next})) {
      return *detail + " in " + input.text;
    }
    from = *next;
  }
  return std::nullopt;
}

}

TEST_CASE("every footer rule of the system zones matches the previous engine "
          "at each transition of the 400-year cycle")
{
  for (const auto footer : SYSTEM_FOOTERS) {
    const auto detail = compareEveryTransition(footer);
    CAPTURE(footer, detail.value_or(std::string{"agrees"}));
    CHECK(!detail.has_value());
  }
}

TEST_CASE("the largest offsets, hours and default daylight rules match the "
          "previous engine at each transition")
{
  for (const auto text : EDGE_RULES) {
    const auto detail = compareEveryTransition(text);
    CAPTURE(text, detail.value_or(std::string{"agrees"}));
    CHECK(!detail.has_value());
  }
}

TEST_CASE("random POSIX rules within the parser limits match the previous "
          "engine at seeded instants, transitions and local times")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "posix tz equivalence",
                   .seed = RULE_SEED,
                   .generate = randomRule,
                   .check = checkRule});
}
