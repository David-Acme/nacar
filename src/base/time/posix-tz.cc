#include "base/time/posix-tz.hxx"

#include <array>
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
constexpr std::int32_t WINDOW_YEARS_BEFORE = 2;
constexpr std::int32_t WINDOW_YEARS_AFTER = 1;
constexpr std::int32_t CYCLE_YEARS = 400;
constexpr std::int64_t SECONDS_PER_DAY = 86400;
constexpr std::int64_t DAYS_PER_WEEK = 7;
constexpr std::int64_t DAYS_PER_CYCLE = 146097;
constexpr std::int64_t EPOCH_DAY_OFFSET_FROM_0000 = 719468;
constexpr std::int64_t EPOCH_WEEKDAY_SUNDAY_ZERO = 4;
constexpr std::array<std::int64_t, 12> DAYS_IN_COMMON_YEAR_MONTHS =
    {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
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

struct NumberRequest
{
  std::string_view& text;
  std::int32_t minimum = 0;
  std::int32_t maximum = 0;
};

std::optional<std::int32_t> parseNumber(NumberRequest request)
{
  auto& text = request.text;
  if (text.empty() || !isDigit(text.front())) {
    return std::nullopt;
  }
  auto value = std::int32_t{0};
  while (!text.empty() && isDigit(text.front())) {
    value = value * 10 + (text.front() - '0');
    if (value > request.maximum) {
      return std::nullopt;
    }
    text.remove_prefix(1);
  }
  if (value < request.minimum) {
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
  const auto hours = parseNumber(
      NumberRequest{.text = text, .minimum = 0, .maximum = maximumHours});
  if (!hours) {
    return std::nullopt;
  }
  auto seconds = *hours * SECONDS_PER_HOUR;
  if (consume(text, ':')) {
    const auto minutes = parseNumber(
        NumberRequest{.text = text, .minimum = 0, .maximum = MAX_CLOCK_PART});
    if (!minutes) {
      return std::nullopt;
    }
    seconds += *minutes * SECONDS_PER_MINUTE;
    if (consume(text, ':')) {
      const auto secondsPart = parseNumber(
          NumberRequest{.text = text, .minimum = 0, .maximum = MAX_CLOCK_PART});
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
    const auto dayNumber = parseNumber(
        NumberRequest{.text = text, .minimum = 1, .maximum = MAX_DAY_NUMBER});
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
    const auto month = parseNumber(
        NumberRequest{.text = text, .minimum = 1, .maximum = MAX_MONTH});
    if (!month || !consume(text, '.')) {
      return std::nullopt;
    }
    const auto week = parseNumber(
        NumberRequest{.text = text, .minimum = 1, .maximum = MAX_WEEK});
    if (!week || !consume(text, '.')) {
      return std::nullopt;
    }
    const auto weekday = parseNumber(
        NumberRequest{.text = text, .minimum = 0, .maximum = MAX_WEEKDAY});
    if (!weekday) {
      return std::nullopt;
    }
    return TransitionDate{.form = DateForm::monthWeekDay,
                          .dayNumber = 0,
                          .month = *month,
                          .week = *week,
                          .weekday = *weekday};
  }
  const auto dayNumber = parseNumber(
      NumberRequest{.text = text, .minimum = 0, .maximum = MAX_DAY_NUMBER});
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

std::int64_t wrapToCycle(std::int64_t utcSeconds)
{
  const auto remainder = utcSeconds % SECONDS_PER_CYCLE;
  return remainder < 0 ? remainder + SECONDS_PER_CYCLE : remainder;
}

std::int64_t firstDayOfMonth(std::int64_t year, std::int64_t month)
{
  const auto shiftedYear = month <= 2 ? year - 1 : year;
  const auto era = (shiftedYear >= 0 ? shiftedYear : shiftedYear - 399) / 400;
  const auto yearOfEra = shiftedYear - era * 400;
  const auto monthFromMarch = month > 2 ? month - 3 : month + 9;
  const auto dayOfYear = (153 * monthFromMarch + 2) / 5;
  const auto dayOfEra =
      yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
  return era * DAYS_PER_CYCLE + dayOfEra - EPOCH_DAY_OFFSET_FROM_0000;
}

std::int64_t yearOfDay(std::int64_t day)
{
  const auto shifted = day + EPOCH_DAY_OFFSET_FROM_0000;
  const auto era = (shifted >= 0 ? shifted : shifted - (DAYS_PER_CYCLE - 1)) /
                   DAYS_PER_CYCLE;
  const auto dayOfEra = shifted - era * DAYS_PER_CYCLE;
  const auto yearOfEra =
      (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
  const auto dayOfYear =
      dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
  const auto monthFromMarch = (5 * dayOfYear + 2) / 153;
  const auto month =
      monthFromMarch < 10 ? monthFromMarch + 3 : monthFromMarch - 9;
  return yearOfEra + era * 400 + (month <= 2 ? 1 : 0);
}

std::int32_t yearOf(std::int64_t utcSeconds)
{
  return static_cast<std::int32_t>(yearOfDay(utcSeconds / SECONDS_PER_DAY));
}

bool isLeapYear(std::int64_t year)
{
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

std::int64_t weekdaySundayZero(std::int64_t day)
{
  return ((day + EPOCH_WEEKDAY_SUNDAY_ZERO) % DAYS_PER_WEEK + DAYS_PER_WEEK) %
         DAYS_PER_WEEK;
}

std::int64_t daysInMonth(std::int32_t year, std::int64_t month)
{
  if (month == 2 && isLeapYear(year)) {
    return 29;
  }
  return DAYS_IN_COMMON_YEAR_MONTHS.at(static_cast<std::size_t>(month - 1));
}

std::int64_t monthWeekDayDay(const TransitionDate& date, std::int32_t year)
{
  const auto month = static_cast<std::int64_t>(date.month);
  const auto first = firstDayOfMonth(year, month);
  const auto offset =
      (date.weekday - weekdaySundayZero(first) + DAYS_PER_WEEK) % DAYS_PER_WEEK;
  const auto day = first + offset + (date.week - 1) * DAYS_PER_WEEK;
  return day >= first + daysInMonth(year, month) ? day - DAYS_PER_WEEK : day;
}

std::int64_t transitionDay(const TransitionDate& date, std::int32_t year)
{
  if (date.form == DateForm::monthWeekDay) {
    return monthWeekDayDay(date, year);
  }
  const auto january1 = firstDayOfMonth(year, 1);
  if (date.form == DateForm::julianZeroBased) {
    return january1 + date.dayNumber;
  }
  const auto leapShift =
      isLeapYear(year) && date.dayNumber >= FIRST_LEAP_SHIFTED_DAY ? 1 : 0;
  return january1 + date.dayNumber - 1 + leapShift;
}

struct TransitionRequest
{
  const Transition& transition;
  std::int32_t year = 0;
  std::int32_t utcOffsetSeconds = 0;
};

std::int64_t instantOf(TransitionRequest request)
{
  return transitionDay(request.transition.date, request.year) *
             SECONDS_PER_DAY +
         request.transition.localSeconds - request.utcOffsetSeconds;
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
        TransitionRequest{.transition = dst.start,
                          .year = candidate,
                          .utcOffsetSeconds = rule.standardUtcOffsetSeconds});
    const auto end = instantOf(
        TransitionRequest{.transition = dst.end,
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

bool startsAt(const PosixTzRule& rule, std::int64_t utcSeconds)
{
  if (!rule.dst) {
    return false;
  }
  const auto& dst = *rule.dst;
  const auto year = yearOf(utcSeconds);
  for (auto candidate = year - WINDOW_YEARS_BEFORE;
       candidate <= year + WINDOW_YEARS_AFTER; ++candidate) {
    if (instantOf(TransitionRequest{.transition = dst.start,
                                    .year = candidate,
                                    .utcOffsetSeconds =
                                        rule.standardUtcOffsetSeconds}) ==
        utcSeconds) {
      return true;
    }
  }
  return false;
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
  for (auto candidate = firstYear; candidate <= firstYear + CYCLE_YEARS + 1;
       ++candidate) {
    const auto yearStart =
        firstDayOfMonth(candidate, 1) * SECONDS_PER_DAY - RULE_SPREAD_SECONDS;
    if (next && yearStart > *next) {
      break;
    }
    const auto start = instantOf(
        TransitionRequest{.transition = dst.start,
                          .year = candidate,
                          .utcOffsetSeconds = rule.standardUtcOffsetSeconds});
    if (!next && start > cycle && dst.dstUtcOffsetSeconds != current) {
      next = start;
    }
    const auto end = instantOf(
        TransitionRequest{.transition = dst.end,
                          .year = candidate,
                          .utcOffsetSeconds = dst.dstUtcOffsetSeconds});
    if (!next && end > cycle &&
        (startsAt(rule, end) ? dst.dstUtcOffsetSeconds
                             : rule.standardUtcOffsetSeconds) != current) {
      next = end;
    }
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
