#include "compiler/check/number-literal.hxx"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

namespace nacar::check
{
namespace
{
constexpr auto DECIMAL_BASE = std::int64_t{10};
constexpr auto INT64_LIMIT = std::numeric_limits<std::int64_t>::max();

constexpr std::int64_t powerOfTen(std::uint32_t exponent)
{
  auto result = std::int64_t{1};
  for (auto step = std::uint32_t{0}; step < exponent; ++step) {
    result *= DECIMAL_BASE;
  }
  return result;
}

std::optional<std::int64_t> scaledValue(std::string_view text,
                                        std::uint32_t decimals)
{
  auto value = std::int64_t{0};
  auto index = std::size_t{0};
  for (; index < text.size() && text[index] != '.'; ++index) {
    const auto digit = std::int64_t{text[index] - '0'};
    if (value > (INT64_LIMIT - digit) / DECIMAL_BASE) {
      return std::nullopt;
    }
    value = value * DECIMAL_BASE + digit;
  }
  for (auto step = std::uint32_t{0}; step < decimals; ++step) {
    if (value > INT64_LIMIT / DECIMAL_BASE) {
      return std::nullopt;
    }
    value *= DECIMAL_BASE;
  }
  auto weight = powerOfTen(decimals);
  for (++index; index < text.size(); ++index) {
    weight /= DECIMAL_BASE;
    const auto digit = std::int64_t{text[index] - '0'};
    if (weight == 0) {
      if (digit != 0) {
        return std::nullopt;
      }
      continue;
    }
    if (value > INT64_LIMIT - digit * weight) {
      return std::nullopt;
    }
    value += digit * weight;
  }
  return value;
}

NumberLiteral scaledLiteral(std::string_view number, std::uint32_t decimals,
                            NumberClass cls)
{
  const auto value = scaledValue(number, decimals);
  if (!value.has_value()) {
    return NumberLiteral{.cls = NumberClass::notRepresentable, .value = 0};
  }
  return NumberLiteral{.cls = cls, .value = *value};
}
}

NumberLiteral classifyNumber(std::string_view number, std::string_view unit)
{
  if (unit.empty()) {
    if (number == UNITLESS_ZERO) {
      return NumberLiteral{.cls = NumberClass::zero, .value = 0};
    }
    return NumberLiteral{.cls = NumberClass::missingUnit, .value = 0};
  }
  if (unit == UNIT_DP) {
    return scaledLiteral(number, LENGTH_DECIMALS, NumberClass::length);
  }
  if (unit == UNIT_MS) {
    return scaledLiteral(number, 0, NumberClass::duration);
  }
  if (unit == UNIT_S) {
    return scaledLiteral(number, DURATION_DECIMALS, NumberClass::duration);
  }
  return NumberLiteral{.cls = NumberClass::unknownUnit, .value = 0};
}
}
