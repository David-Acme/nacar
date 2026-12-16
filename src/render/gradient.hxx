#pragma once

#include "render/blend.hxx"
#include "render/display-list.hxx"

#include <span>

namespace nacar::render
{
struct GradientSample
{
  const Gradient& gradient;
  std::span<const GradientStop> stops;
  Point point;
};

Premultiplied sampleGradient(const GradientSample& sample);
}
