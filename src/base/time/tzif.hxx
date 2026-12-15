#pragma once

#include "base/time/posix-tz.hxx"

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <vector>

namespace nacar::tz_detail
{
inline constexpr std::int32_t MIN_UTC_OFFSET_SECONDS = -89999;
inline constexpr std::int32_t MAX_UTC_OFFSET_SECONDS = 93599;

struct TzifType
{
  std::int32_t utcOffsetSeconds = 0;
  bool isDst = false;
};

struct TzifData
{
  std::vector<std::int64_t> transitionTimes;
  std::vector<std::uint8_t> transitionTypes;
  std::vector<TzifType> types;
  std::optional<PosixTzRule> footer;
};

Result<TzifData> parseTzif(std::span<const std::uint8_t> bytes);
}
