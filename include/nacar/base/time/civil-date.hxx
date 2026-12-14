#pragma once

#include <chrono>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>

namespace nacar
{
using CivilDate = std::chrono::year_month_day;

Result<CivilDate> parseCivilDate(std::string_view text);
Result<std::string> formatCivilDate(CivilDate date);

constexpr CivilDate nextDay(CivilDate date) noexcept
{
  return CivilDate{std::chrono::sys_days{date} + std::chrono::days{1}};
}
}
