#include "base/money/wide-integer.hxx"

#include <cstdint>

namespace nacar::wide
{
namespace
{
constexpr std::uint64_t HALF_BITS = 32U;
constexpr std::uint64_t HALF_MASK = 0xFFFFFFFFU;
constexpr std::uint64_t WORD_BITS = 64U;
constexpr std::uint64_t WIDE_BITS = 128U;
constexpr std::uint64_t WORD_TOP_BIT = 63U;

bool bitAt(Unsigned128 value, std::uint64_t index)
{
  if (index >= WORD_BITS) {
    return ((value.high >> (index - WORD_BITS)) & 1U) != 0;
  }
  return ((value.low >> index) & 1U) != 0;
}

void setBit(Unsigned128& value, std::uint64_t index)
{
  if (index >= WORD_BITS) {
    value.high |= std::uint64_t{1} << (index - WORD_BITS);
    return;
  }
  value.low |= std::uint64_t{1} << index;
}
}

Unsigned128 multiply(std::uint64_t left, std::uint64_t right)
{
  const auto leftLow = left & HALF_MASK;
  const auto leftHigh = left >> HALF_BITS;
  const auto rightLow = right & HALF_MASK;
  const auto rightHigh = right >> HALF_BITS;
  const auto lowProduct = leftLow * rightLow;
  const auto crossLow = leftLow * rightHigh;
  const auto crossHigh = leftHigh * rightLow;
  const auto highProduct = leftHigh * rightHigh;
  const auto middle = (lowProduct >> HALF_BITS) + (crossLow & HALF_MASK) +
                      (crossHigh & HALF_MASK);
  return Unsigned128{.high = highProduct + (crossLow >> HALF_BITS) +
                             (crossHigh >> HALF_BITS) + (middle >> HALF_BITS),
                     .low = ((middle & HALF_MASK) << HALF_BITS) |
                            (lowProduct & HALF_MASK)};
}

Division divide(Unsigned128 dividend, std::uint64_t divisor)
{
  auto result = Division{};
  for (auto index = WIDE_BITS; index > 0; --index) {
    const auto bit = index - 1;
    const auto carry = (result.remainder >> WORD_TOP_BIT) != 0;
    result.remainder = (result.remainder << 1U) |
                       static_cast<std::uint64_t>(bitAt(dividend, bit));
    if (carry || result.remainder >= divisor) {
      result.remainder -= divisor;
      setBit(result.quotient, bit);
    }
  }
  return result;
}
}
