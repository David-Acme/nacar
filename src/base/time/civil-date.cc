#include <charconv>
#include <chrono>
#include <fmt/format.h>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace nacar
{
namespace
{
constexpr int MAX_YEAR = 9999;

std::optional<unsigned> readNumber(std::string_view text)
{
  auto value = 0U;
  const auto* const end = text.data() + text.size();
  const auto [last, error] = std::from_chars(text.data(), end, value);
  if (error != std::errc{} || last != end) {
    return std::nullopt;
  }
  return value;
}
}

Result<CivilDate> parseCivilDate(std::string_view text)
{
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') {
    return fail(time_errors::INVALID_DATE);
  }
  const auto year = readNumber(text.substr(0, 4));
  const auto month = readNumber(text.substr(5, 2));
  const auto day = readNumber(text.substr(8, 2));
  if (!year || !month || !day) {
    return fail(time_errors::INVALID_DATE);
  }
  const auto date =
      CivilDate{std::chrono::year{static_cast<int>(*year)},
                std::chrono::month{*month}, std::chrono::day{*day}};
  if (!date.ok()) {
    return fail(time_errors::INVALID_DATE);
  }
  return date;
}

Result<std::string> formatCivilDate(CivilDate date)
{
  const auto year = static_cast<int>(date.year());
  if (!date.ok() || year < 0 || year > MAX_YEAR) {
    return fail(time_errors::INVALID_DATE);
  }
  return fmt::format("{:04}-{:02}-{:02}", static_cast<int>(date.year()),
                     static_cast<unsigned>(date.month()),
                     static_cast<unsigned>(date.day()));
}
}
