#pragma once

namespace nacar::gpu
{
struct Float4
{
  float x = 0;
  float y = 0;
  float z = 0;
  float w = 0;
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
};

static_assert(sizeof(RectInstance) == 112);
}
