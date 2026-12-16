#pragma once

#include "render/display-list.hxx"

#include <cstddef>
#include <cstdint>

namespace nacar::render
{
struct Premultiplied
{
  std::uint8_t red = 0;
  std::uint8_t green = 0;
  std::uint8_t blue = 0;
  std::uint8_t alpha = 0;
};

Premultiplied premultiply(Color color);
Premultiplied scale(Premultiplied source, std::uint8_t coverage);
void composeOver(std::byte* destination, Premultiplied source);
std::uint8_t multiplyCoverage(std::uint8_t first, std::uint8_t second);
std::uint8_t byteFromUnit(double unit);
std::uint8_t byteFromLevel(double level);
}
