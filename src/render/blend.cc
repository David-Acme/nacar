#include "render/blend.hxx"

#include "render/display-list.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace nacar::render
{
namespace
{
constexpr unsigned MAX_LEVEL = 255;
constexpr unsigned ROUNDING_BIAS = 127;
constexpr double ROUNDING_OFFSET = 0.5;

std::uint8_t mul255(unsigned first, unsigned second)
{
  return static_cast<std::uint8_t>((first * second + ROUNDING_BIAS) /
                                   MAX_LEVEL);
}

}

Premultiplied premultiply(Color color)
{
  return Premultiplied{
      .red = mul255(color.red, color.alpha),
      .green = mul255(color.green, color.alpha),
      .blue = mul255(color.blue, color.alpha),
      .alpha = color.alpha,
  };
}

Premultiplied scale(Premultiplied source, std::uint8_t coverage)
{
  return Premultiplied{
      .red = mul255(source.red, coverage),
      .green = mul255(source.green, coverage),
      .blue = mul255(source.blue, coverage),
      .alpha = mul255(source.alpha, coverage),
  };
}

void composeOver(std::byte* destination, Premultiplied source)
{
  const auto inverseAlpha = MAX_LEVEL - static_cast<unsigned>(source.alpha);
  const auto compose = [inverseAlpha](std::byte backdrop,
                                      std::uint8_t sourceLevel) {
    const auto backdropLevel = std::to_integer<unsigned>(backdrop);
    const auto sum = static_cast<unsigned>(sourceLevel) +
                     mul255(backdropLevel, inverseAlpha);
    return static_cast<std::byte>(sum);
  };
  destination[0] = compose(destination[0], source.red);
  destination[1] = compose(destination[1], source.green);
  destination[2] = compose(destination[2], source.blue);
  destination[3] = compose(destination[3], source.alpha);
}

std::uint8_t multiplyCoverage(std::uint8_t first, std::uint8_t second)
{
  return mul255(first, second);
}

std::uint8_t byteFromUnit(double unit)
{
  return byteFromLevel(std::min(std::max(unit, 0.0), 1.0) * 255.0);
}

std::uint8_t byteFromLevel(double level)
{
  const auto clamped = level > 0.0 ? std::min(level, 255.0) : 0.0;
  return static_cast<std::uint8_t>(clamped + ROUNDING_OFFSET);
}
}
