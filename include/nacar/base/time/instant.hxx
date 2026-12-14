#pragma once

#include <chrono>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>

namespace nacar
{
using Duration = std::chrono::milliseconds;
using Instant = std::chrono::sys_time<Duration>;
using SteadyTime = std::chrono::steady_clock::time_point;

constexpr Instant instantFromEpochMs(std::int64_t value) noexcept
{
  return Instant{Duration{value}};
}

constexpr std::int64_t epochMs(Instant value) noexcept
{
  return value.time_since_epoch().count();
}

Result<std::string> formatInstant(Instant value);
Result<Instant> parseInstant(std::string_view text);
}
