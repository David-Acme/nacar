#include "base/time/posix-tz.hxx"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <string_view>

namespace nacar::tz_detail
{
namespace
{
constexpr std::int32_t SECONDS_PER_MINUTE = 60;
constexpr std::int32_t SECONDS_PER_HOUR = 3600;
constexpr std::int32_t DEFAULT_TRANSITION_SECONDS = 2 * SECONDS_PER_HOUR;
constexpr std::int32_t MAX_OFFSET_HOURS = 24;
constexpr std::int32_t MAX_TRANSITION_HOURS = 167;
constexpr std::int32_t MAX_CLOCK_PART = 59;
constexpr std::int32_t MAX_DAY_NUMBER = 365;
constexpr std::int32_t FIRST_LEAP_SHIFTED_DAY = 60;
constexpr std::int32_t MAX_MONTH = 12;
constexpr std::int32_t MAX_WEEK = 5;
constexpr std::int32_t MAX_WEEKDAY = 6;
constexpr std::size_t MIN_NAME_LENGTH = 3;
constexpr std::size_t MAX_NAME_LENGTH = 255;
constexpr std::int32_t WINDOW_YEARS_BEFORE = 4;
constexpr std::int32_t WINDOW_YEARS_AFTER = 2;
constexpr std::int32_t CYCLE_YEARS = 400;
constexpr std::int64_t SECONDS_PER_DAY = 86400;
constexpr std::int64_t DAYS_PER_WEEK = 7;
constexpr std::int64_t DAYS_PER_CYCLE = 146097;
constexpr std::int64_t SECONDS_PER_CYCLE = DAYS_PER_CYCLE * SECONDS_PER_DAY;
constexpr std::int64_t RULE_SPREAD_SECONDS = 10 * SECONDS_PER_DAY;

constexpr Transition DEFAULT_START{.date = {.form = DateForm::monthWeekDay,
                                            .dayNumber = 0,
                                            .month = 3,
                                            .week = 2,
                                            .weekday = 0},
                                   .localSeconds = DEFAULT_TRANSITION_SECONDS};

constexpr Transition DEFAULT_END{.date = {.form = DateForm::monthWeekDay,
                                          .dayNumber = 0,
                                          .month = 11,
                                          .week = 1,
                                          .weekday = 0},
                                 .localSeconds = DEFAULT_TRANSITION_SECONDS};

bool isDigit(char character)
{
  return character >= '0' && character <= '9';
}

bool isLetter(char character)
{
  return (character >= 'a' && character <= 'z') ||
         (character >= 'A' && character <= 'Z');
}

bool isQuotedNameCharacter(char character)
{
  return isDigit(character) || isLetter(character) || character == '+' ||
         character == '-';
}

bool consume(std::string_view& text, char expected)
{
  if (text.empty() || text.front() != expected) {
    return false;
  }
  text.remove_prefix(1);
  return true;
}

std::optional<std::int32_t>
parseNumber(std::string_view& text, std::int32_t minimum, std::int32_t maximum)
{
  if (text.empty() || !isDigit(text.front())) {
    return std::nullopt;
  }
  auto value = std::int32_t{0};
  while (!text.empty() && isDigit(text.front())) {
    value = value * 10 + (text.front() - '0');
    if (value > maximum) {
      return std::nullopt;
    }
    text.remove_prefix(1);
  }
  if (value < minimum) {
    return std::nullopt;
  }
  return value;
}

std::optional<std::int32_t> parseClock(std::string_view& text,
                                       std::int32_t maximumHours)
{
  const auto negative = consume(text, '-');
  if (!negative) {
    consume(text, '+');
  }
  const auto hours = parseNumber(text, 0, maximumHours);
  if (!hours) {
    return std::nullopt;
  }
  auto seconds = *hours * SECONDS_PER_HOUR;
  if (consume(text, ':')) {
    const auto minutes = parseNumber(text, 0, MAX_CLOCK_PART);
    if (!minutes) {
      return std::nullopt;
    }
    seconds += *minutes * SECONDS_PER_MINUTE;
    if (consume(text, ':')) {
      const auto secondsPart = parseNumber(text, 0, MAX_CLOCK_PART);
      if (!secondsPart) {
        return std::nullopt;
      }
      seconds += *secondsPart;
    }
  }
  return negative ? -seconds : seconds;
}

bool consumeName(std::string_view& text)
{
  if (consume(text, '<')) {
    const auto close = text.find('>');
    if (close == std::string_view::npos || close < MIN_NAME_LENGTH ||
        close > MAX_NAME_LENGTH) {
      return false;
    }
    for (const auto character : text.substr(0, close)) {
      if (!isQuotedNameCharacter(character)) {
        return false;
      }
    }
    text.remove_prefix(close + 1);
    return true;
  }
  auto length = std::size_t{0};
  while (length < text.size() && isLetter(text[length])) {
    ++length;
  }
  if (length < MIN_NAME_LENGTH || length > MAX_NAME_LENGTH) {
    return false;
  }
  text.remove_prefix(length);
  return true;
}

std::optional<TransitionDate> parseDate(std::string_view& text)
{
  if (consume(text, 'J')) {
    const auto dayNumber = parseNumber(text, 1, MAX_DAY_NUMBER);
    if (!dayNumber) {
      return std::nullopt;
    }
    return TransitionDate{.form = DateForm::julianNoLeap,
                          .dayNumber = *dayNumber,
                          .month = 0,
                          .week = 0,
                          .weekday = 0};
  }
  if (consume(text, 'M')) {
    const auto month = parseNumber(text, 1, MAX_MONTH);
    if (!month || !consume(text, '.')) {
      return std::nullopt;
    }
    const auto week = parseNumber(text, 1, MAX_WEEK);
    if (!week || !consume(text, '.')) {
      return std::nullopt;
    }
    const auto weekday = parseNumber(text, 0, MAX_WEEKDAY);
    if (!weekday) {
      return std::nullopt;
    }
    return TransitionDate{.form = DateForm::monthWeekDay,
                          .dayNumber = 0,
                          .month = *month,
                          .week = *week,
                          .weekday = *weekday};
  }
  const auto dayNumber = parseNumber(text, 0, MAX_DAY_NUMBER);
  if (!dayNumber) {
    return std::nullopt;
  }
  return TransitionDate{.form = DateForm::julianZeroBased,
                        .dayNumber = *dayNumber,
                        .month = 0,
                        .week = 0,
                        .weekday = 0};
}

std::optional<Transition> parseTransition(std::string_view& text)
{
  const auto date = parseDate(text);
  if (!date) {
    return std::nullopt;
  }
  auto localSeconds = DEFAULT_TRANSITION_SECONDS;
  if (consume(text, '/')) {
    const auto clock = parseClock(text, MAX_TRANSITION_HOURS);
    if (!clock) {
      return std::nullopt;
    }
    localSeconds = *clock;
  }
  return Transition{.date = *date, .localSeconds = localSeconds};
}

std::optional<PosixTzRule> parseTzString(std::string_view text)
{
  if (!consumeName(text)) {
    return std::nullopt;
  }
  const auto standard = parseClock(text, MAX_OFFSET_HOURS);
  if (!standard) {
    return std::nullopt;
  }
  auto rule =
      PosixTzRule{.standardUtcOffsetSeconds = -*standard, .dst = std::nullopt};
  if (text.empty()) {
    return rule;
  }
  if (!consumeName(text)) {
    return std::nullopt;
  }
  auto daylight = *standard - SECONDS_PER_HOUR;
  if (!text.empty() && text.front() != ',') {
    const auto parsed = parseClock(text, MAX_OFFSET_HOURS);
    if (!parsed) {
      return std::nullopt;
    }
    daylight = *parsed;
  }
  auto dst = DstRules{.dstUtcOffsetSeconds = -daylight,
                      .start = DEFAULT_START,
                      .end = DEFAULT_END};
  if (!text.empty()) {
    if (!consume(text, ',')) {
      return std::nullopt;
    }
    const auto start = parseTransition(text);
    if (!start || !consume(text, ',')) {
      return std::nullopt;
    }
    const auto end = parseTransition(text);
    if (!end) {
      return std::nullopt;
    }
    dst.start = *start;
    dst.end = *end;
  }
  if (!text.empty()) {
    return std::nullopt;
  }
  rule.dst = dst;
  return rule;
}

std::int64_t floorDiv(std::int64_t value, std::int64_t divisor)
{
  const auto quotient = value / divisor;
  return value % divisor < 0 ? quotient - 1 : quotient;
}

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
  const auto date = std::chrono::year_month_day{
      sysDaysOf(floorDiv(utcSeconds, SECONDS_PER_DAY))};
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

std::int64_t instantOf(const Transition& transition, std::int32_t year,
                       std::int32_t utcOffsetSeconds)
{
  return transitionDay(transition.date, year) * SECONDS_PER_DAY +
         transition.localSeconds - utcOffsetSeconds;
}

ZoneOffset stateAt(const PosixTzRule& rule, std::int64_t utcSeconds)
{
  if (!rule.dst) {
    return {rule.standardUtcOffsetSeconds, false};
  }
  const auto& dst = *rule.dst;
  const auto year = yearOf(utcSeconds);
  auto lastStart = std::optional<std::int64_t>{};
  auto lastEnd = std::optional<std::int64_t>{};
  for (auto candidate = year - WINDOW_YEARS_BEFORE;
       candidate <= year + WINDOW_YEARS_AFTER; ++candidate) {
    const auto start =
        instantOf(dst.start, candidate, rule.standardUtcOffsetSeconds);
    const auto end = instantOf(dst.end, candidate, dst.dstUtcOffsetSeconds);
    if (start <= utcSeconds && (!lastStart || start > *lastStart)) {
      lastStart = start;
    }
    if (end <= utcSeconds && (!lastEnd || end > *lastEnd)) {
      lastEnd = end;
    }
  }
  const auto inDst = lastStart && (!lastEnd || *lastEnd <= *lastStart);
  if (inDst) {
    return {dst.dstUtcOffsetSeconds, true};
  }
  return {rule.standardUtcOffsetSeconds, false};
}
}

Result<PosixTzRule> parsePosixTz(std::string_view text)
{
  if (const auto rule = parseTzString(text)) {
    return *rule;
  }
  return fail(time_errors::INVALID_TZ_RULE);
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
    if (instant > cycle && (!next || instant < *next) &&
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
    consider(instantOf(dst.start, candidate, rule.standardUtcOffsetSeconds));
    consider(instantOf(dst.end, candidate, dst.dstUtcOffsetSeconds));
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
}
