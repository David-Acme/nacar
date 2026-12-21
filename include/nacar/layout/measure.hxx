#pragma once

#include <cstdint>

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
  std::uint32_t key = 0;
};

struct Size
{
  float width = 0.0F;
  float height = 0.0F;
};

using MeasureCallback = Size (*)(void* context, const MeasureRequest& request);

struct MeasureFunction
{
  MeasureCallback callback = nullptr;
  void* context = nullptr;
  std::uint32_t key = 0;
};
}
