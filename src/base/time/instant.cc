#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <string>
#include <string_view>

namespace nacar
{
namespace
{
constexpr std::size_t LOCAL_LENGTH = 19;
constexpr std::size_t OFFSET_LENGTH = 6;
constexpr std::size_t MAX_FRACTION_DIGITS = 9;
constexpr std::size_t MILLIS_DIGITS = 3;
constexpr int DECIMAL_BASE = 10;
constexpr int MINUTES_PER_HOUR = 60;
constexpr int MAX_HOUR = 23;
constexpr int MAX_MINUTE = 59;
constexpr int MAX_SECOND = 59;
constexpr std::int64_t MIN_SUPPORTED_MS = -62167219200000;
constexpr std::int64_t MAX_SUPPORTED_MS = 253402300799999;

bool isDigit(char value)
{
  return value >= '0' && value <= '9';
}

bool isSupported(Instant value)
{
  return epochMs(value) >= MIN_SUPPORTED_MS &&
         epochMs(value) <= MAX_SUPPORTED_MS;
}

struct DigitsRequest
{
  std::string_view text;
  std::size_t offset = 0;
  std::size_t width = 0;
};

std::optional<int> readDigits(const DigitsRequest& request)
{
  auto value = 0;
  for (auto index = request.offset; index < request.offset + request.width;
       ++index) {
    if (!isDigit(request.text[index])) {
      return std::nullopt;
    }
    value = value * DECIMAL_BASE + (request.text[index] - '0');
  }
  return value;
}

bool hasLocalSeparators(std::string_view text)
{
  return text[4] == '-' && text[7] == '-' &&
         (text[10] == 'T' || text[10] == 't') && text[13] == ':' &&
         text[16] == ':';
}

std::optional<int> readFractionMs(std::string_view& rest)
{
  if (!rest.starts_with('.')) {
    return 0;
  }
  rest.remove_prefix(1);
  auto digits = std::size_t{0};
  while (digits < rest.size() && isDigit(rest[digits])) {
    ++digits;
  }
  if (digits == 0 || digits > MAX_FRACTION_DIGITS) {
    return std::nullopt;
  }
  auto millis = 0;
  for (auto index = std::size_t{0}; index < MILLIS_DIGITS; ++index) {
    const auto digit = index < digits ? rest[index] - '0' : 0;
    millis = millis * DECIMAL_BASE + digit;
  }
  rest.remove_prefix(digits);
  return millis;
}

std::optional<int> readOffsetMinutes(std::string_view rest)
{
  if (rest == "Z" || rest == "z") {
    return 0;
  }
  if (rest.size() != OFFSET_LENGTH || (rest[0] != '+' && rest[0] != '-') ||
      rest[3] != ':') {
    return std::nullopt;
  }
  const auto hours =
      readDigits(DigitsRequest{.text = rest, .offset = 1, .width = 2});
  const auto minutes =
      readDigits(DigitsRequest{.text = rest, .offset = 4, .width = 2});
  if (!hours || !minutes || *hours > MAX_HOUR || *minutes > MAX_MINUTE) {
    return std::nullopt;
  }
  const auto total = *hours * MINUTES_PER_HOUR + *minutes;
  return rest[0] == '-' ? -total : total;
}

std::optional<Instant> readInstant(std::string_view text)
{
  if (text.size() < LOCAL_LENGTH || !hasLocalSeparators(text)) {
    return std::nullopt;
  }
  const auto year =
      readDigits(DigitsRequest{.text = text, .offset = 0, .width = 4});
  const auto month =
      readDigits(DigitsRequest{.text = text, .offset = 5, .width = 2});
  const auto day =
      readDigits(DigitsRequest{.text = text, .offset = 8, .width = 2});
  const auto hour =
      readDigits(DigitsRequest{.text = text, .offset = 11, .width = 2});
  const auto minute =
      readDigits(DigitsRequest{.text = text, .offset = 14, .width = 2});
  const auto second =
      readDigits(DigitsRequest{.text = text, .offset = 17, .width = 2});
  if (!year || !month || !day || !hour || !minute || !second) {
    return std::nullopt;
  }
  const auto date = CivilDate{std::chrono::year{*year},
                              std::chrono::month{static_cast<unsigned>(*month)},
                              std::chrono::day{static_cast<unsigned>(*day)}};
  if (!date.ok() || *hour > MAX_HOUR || *minute > MAX_MINUTE ||
      *second > MAX_SECOND) {
    return std::nullopt;
  }
  auto rest = text.substr(LOCAL_LENGTH);
  const auto millis = readFractionMs(rest);
  if (!millis) {
    return std::nullopt;
  }
  const auto offset = readOffsetMinutes(rest);
  if (!offset) {
    return std::nullopt;
  }
  const auto local = Instant{std::chrono::sys_days{date}} +
                     std::chrono::hours{*hour} + std::chrono::minutes{*minute} +
                     std::chrono::seconds{*second} + Duration{*millis};
  return local - std::chrono::minutes{*offset};
}
}

Result<std::string> formatInstant(Instant value)
{
  if (!isSupported(value)) {
    return fail(time_errors::INSTANT_OUT_OF_RANGE);
  }
  const auto day = std::chrono::floor<std::chrono::sys_days::duration>(value);
  const auto date = CivilDate{day};
  const auto timeOfDay = std::chrono::hh_mm_ss<Duration>{value - day};
  return fmt::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}.{:03}Z",
                     static_cast<int>(date.year()),
                     static_cast<unsigned>(date.month()),
                     static_cast<unsigned>(date.day()),
                     timeOfDay.hours().count(), timeOfDay.minutes().count(),
                     timeOfDay.seconds().count(),
                     timeOfDay.subseconds().count());
}

Result<Instant> parseInstant(std::string_view text)
{
  const auto instant = readInstant(text);
  if (!instant) {
    return fail(time_errors::INVALID_INSTANT);
  }
  if (!isSupported(*instant)) {
    return fail(time_errors::INSTANT_OUT_OF_RANGE);
  }
  return *instant;
}
}
