#pragma once

#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::frame
{
struct RegionPaint
{
  const render::DisplayList& list;
  render::Target target;
  std::span<const render::PixelRect> regions;
};

Result<void> paintRegions(const RegionPaint& request);
Result<void> paintFull(const render::DisplayList& list, render::Target target);
}
