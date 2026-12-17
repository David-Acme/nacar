#pragma once

#include <cstdint>

namespace nacar::gpu
{
struct Float4
{
  float x = 0;
  float y = 0;
  float z = 0;
  float w = 0;
};

struct Uint4
{
  std::uint32_t x = 0;
  std::uint32_t y = 0;
  std::uint32_t z = 0;
  std::uint32_t w = 0;
};

enum class GradientKindCode : std::uint32_t
{
  solid = 0,
  linear = 1,
  radial = 2,
  conic = 3,
};

struct RectInstance
{
  Float4 box;
  Float4 radii;
  Float4 fill;
  Float4 border;
  Float4 clip;
  Float4 clipRadii;
  Float4 params;
  Float4 gradient;
  Uint4 gradientRange;
};

struct ShadowInstance
{
  Float4 box;
  Float4 radius;
  Float4 color;
  Float4 clip;
  Float4 clipRadii;
  Float4 params;
  Float4 reach;
};

struct GradientStopInstance
{
  Float4 color;
  Float4 offset;
};

static_assert(sizeof(RectInstance) == 144);
static_assert(sizeof(ShadowInstance) == 112);
static_assert(sizeof(GradientStopInstance) == 32);
}
