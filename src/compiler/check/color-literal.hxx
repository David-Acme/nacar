#pragma once

#include <cstdint>
#include <string_view>

namespace nacar::check
{
enum class ColorClass : std::uint8_t
{
  valid,
  notHex,
  digitCount
};

struct ColorLiteral
{
  ColorClass cls = ColorClass::digitCount;
  std::uint32_t rgba = 0;
};

ColorLiteral classifyColor(std::string_view text);
}
