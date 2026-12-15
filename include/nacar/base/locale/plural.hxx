#pragma once

#include <concepts>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <type_traits>

namespace nacar
{
enum class PluralCategory : std::uint8_t
{
  zero,
  one,
  two,
  few,
  many,
  other
};

struct PluralOperands
{
  std::string integer;
  std::string fraction;
  std::uint32_t exponent = 0;
};

template <std::integral T>
  requires(!std::same_as<T, bool>)
PluralOperands pluralOperands(T value)
{
  auto magnitude = std::uint64_t{0};
  if constexpr (std::is_signed_v<T>) {
    const auto negative = value < 0;
    const auto distance = negative ? -(value + 1) : value;
    magnitude = static_cast<std::uint64_t>(distance);
    if (negative) {
      ++magnitude;
    }
  }
  else {
    magnitude = static_cast<std::uint64_t>(value);
  }
  return PluralOperands{.integer = std::to_string(magnitude),
                        .fraction = {},
                        .exponent = 0};
}

Result<PluralOperands> parsePluralOperands(std::string_view text);

Result<PluralCategory> cardinalCategory(std::string_view locale,
                                        const PluralOperands& operands);

Result<PluralCategory> ordinalCategory(std::string_view locale,
                                       const PluralOperands& operands);
}
