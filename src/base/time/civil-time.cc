#include <chrono>
#include <cstddef>
#include <fmt/format.h>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <string>
#include <string_view>

namespace nacar
{
namespace
{
constexpr std::size_t CIVIL_TIME_LENGTH = 5;
constexpr std::size_t MINUTE_OFFSET = 3;
constexpr int DECIMAL_BASE = 10;
constexpr int MINUTES_PER_HOUR = 60;
constexpr int HOURS_PER_DAY = 24;
constexpr int MAX_MINUTE = 59;

bool isDigit(char value)
{
  return value >= '0' && value <= '9';
}

std::optional<int> readTwoDigits(std::string_view text, std::size_t offset)
{
  if (!isDigit(text[offset]) || !isDigit(text[offset + 1])) {
    return std::nullopt;
  }
  return (text[offset] - '0') * DECIMAL_BASE + (text[offset + 1] - '0');
}
}

Result<CivilTime> parseCivilTime(std::string_view text)
{
  if (text.size() != CIVIL_TIME_LENGTH || text[2] != ':') {
    return fail(time_errors::INVALID_TIME);
  }
  const auto hour = readTwoDigits(text, 0);
  const auto minute = readTwoDigits(text, MINUTE_OFFSET);
  if (!hour || !minute || *hour >= HOURS_PER_DAY || *minute > MAX_MINUTE) {
    return fail(time_errors::INVALID_TIME);
  }
  return CivilTime{std::chrono::minutes{*hour * MINUTES_PER_HOUR + *minute}};
}

Result<std::string> formatCivilTime(CivilTime time)
{
  if (time.is_negative() || time.hours() >= std::chrono::hours{HOURS_PER_DAY}) {
    return fail(time_errors::INVALID_TIME);
  }
  return fmt::format("{:02}:{:02}", time.hours().count(),
                     time.minutes().count());
}
}
