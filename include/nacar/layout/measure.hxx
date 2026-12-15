#pragma once

#include <cstdint>
#include <functional>

namespace nacar
{
enum class MeasureMode : std::uint8_t
{
  exactly,
  atMost,
  undefined
};

struct Constraint
{
  MeasureMode mode = MeasureMode::undefined;
  float points = 0.0F;
};

struct MeasureRequest
{
  Constraint width{};
  Constraint height{};
};

struct Size
{
  float width = 0.0F;
  float height = 0.0F;
};

using MeasureFunction = std::function<Size(const MeasureRequest&)>;
}
