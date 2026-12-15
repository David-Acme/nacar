#pragma once

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string_view>

namespace nacar::tz_detail
{
enum class DateForm : std::uint8_t
{
  julianNoLeap,
  julianZeroBased,
  monthWeekDay
};

struct TransitionDate
{
  DateForm form;
  std::int32_t dayNumber;
  std::int32_t month;
  std::int32_t week;
  std::int32_t weekday;
};

struct Transition
{
  TransitionDate date;
  std::int32_t localSeconds;
};

struct DstRules
{
  std::int32_t dstUtcOffsetSeconds;
  Transition start;
  Transition end;
};

struct PosixTzRule
{
  std::int32_t standardUtcOffsetSeconds;
  std::optional<DstRules> dst;
};

struct ZoneOffset
{
  std::int32_t utcOffsetSeconds;
  bool isDst;
};

Result<PosixTzRule> parsePosixTz(std::string_view text);
ZoneOffset offsetAt(const PosixTzRule& rule, std::int64_t utcSeconds);
std::optional<std::int64_t> nextTransition(const PosixTzRule& rule,
                                           std::int64_t utcSeconds);
}
