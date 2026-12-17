#include "compiler/check/color-literal.hxx"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace nacar::check
{
namespace
{
constexpr auto NIBBLE_COUNT = std::size_t{8};
constexpr auto OPAQUE_NIBBLE = std::uint32_t{0xF};
constexpr auto BYTE_NIBBLES = std::size_t{2};
constexpr auto BYTE_BITS = 8U;

int hexValue(char digit)
{
  if (digit >= '0' && digit <= '9') {
    return digit - '0';
  }
  if (digit >= 'a' && digit <= 'f') {
    return digit - 'a' + 10;
  }
  if (digit >= 'A' && digit <= 'F') {
    return digit - 'A' + 10;
  }
  return -1;
}

bool isDigitCount(std::size_t count)
{
  return count == 3 || count == 4 || count == 6 || count == 8;
}
}

ColorLiteral classifyColor(std::string_view text)
{
  const auto digits = text.empty() ? text : text.substr(1);
  for (const auto digit : digits) {
    if (hexValue(digit) < 0) {
      return ColorLiteral{.cls = ColorClass::notHex, .rgba = 0};
    }
  }
  if (!isDigitCount(digits.size())) {
    return ColorLiteral{.cls = ColorClass::digitCount, .rgba = 0};
  }
  const auto shorthand = digits.size() == 3 || digits.size() == 4;
  auto nibbles = std::array<std::uint32_t, NIBBLE_COUNT>{};
  auto written = std::size_t{0};
  for (const auto digit : digits) {
    const auto value = static_cast<std::uint32_t>(hexValue(digit));
    nibbles.at(written++) = value;
    if (shorthand) {
      nibbles.at(written++) = value;
    }
  }
  if (written == BYTE_NIBBLES * 3) {
    nibbles.at(written++) = OPAQUE_NIBBLE;
    nibbles.at(written++) = OPAQUE_NIBBLE;
  }
  auto rgba = std::uint32_t{0};
  for (auto channel = std::size_t{0}; channel < NIBBLE_COUNT;
       channel += BYTE_NIBBLES) {
    const auto byte = (nibbles.at(channel) << 4U) | nibbles.at(channel + 1);
    rgba = (rgba << BYTE_BITS) | byte;
  }
  return ColorLiteral{.cls = ColorClass::valid, .rgba = rgba};
}
}
