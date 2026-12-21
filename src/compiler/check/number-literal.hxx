#pragma once

#include <cstdint>
#include <string_view>

namespace nacar::check
{
inline constexpr std::string_view UNITLESS_ZERO = "0";
inline constexpr std::string_view UNIT_DP = "dp";
inline constexpr std::string_view UNIT_MS = "ms";
inline constexpr std::string_view UNIT_S = "s";
inline constexpr std::uint32_t LENGTH_DECIMALS = 6;
inline constexpr std::uint32_t DURATION_DECIMALS = 3;

enum class NumberClass : std::uint8_t
{
  zero,
  length,
  duration,
  missingUnit,
  unknownUnit,
  notRepresentable
};

struct NumberLiteral
{
  NumberClass cls = NumberClass::notRepresentable;
  std::int64_t value = 0;
};

NumberLiteral classifyNumber(std::string_view number, std::string_view unit);
}
