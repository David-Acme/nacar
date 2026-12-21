#include "frame/frame-paint.hxx"

#include "render/display-list.hxx"
#include "render/paint.hxx"
#include "render/validate.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::frame
{
namespace
{
constexpr std::size_t RGBA_BYTES = 4;

void clearRegion(const render::Target& target, const render::PixelRect& region)
{
  const auto left = std::max<std::int64_t>(region.x, 0);
  const auto top = std::max<std::int64_t>(region.y, 0);
  const auto right =
      std::min<std::int64_t>(static_cast<std::int64_t>(region.x) + region.width,
                             target.width);
  const auto bottom =
      std::min<std::int64_t>(static_cast<std::int64_t>(region.y) +
                                 region.height,
                             target.height);
  if (right <= left || bottom <= top) {
    return;
  }
  const auto bytes = static_cast<std::size_t>(right - left) * RGBA_BYTES;
  for (auto row = top; row < bottom; ++row) {
    const auto offset = static_cast<std::size_t>(row) * target.stride +
                        static_cast<std::size_t>(left) * RGBA_BYTES;
    std::ranges::fill(target.pixels.subspan(offset, bytes), std::byte{0});
  }
}
}

Result<void> paintRegions(const RegionPaint& request)
{
  if (auto check = render::validateTarget(request.target); !check) {
    return check;
  }
  if (auto check = render::validateDamage(request.regions); !check) {
    return check;
  }
  if (auto check = render::validateList(request.list); !check) {
    return check;
  }
  for (const auto& region : request.regions) {
    clearRegion(request.target, region);
  }
  return render::paint(render::PaintRequest{
      .list = request.list,
      .target = request.target,
      .damage = request.regions,
  });
}

Result<void> paintFull(const render::DisplayList& list, render::Target target)
{
  const auto whole = render::PixelRect{
      .x = 0,
      .y = 0,
      .width = static_cast<std::int32_t>(target.width),
      .height = static_cast<std::int32_t>(target.height),
  };
  return paintRegions(RegionPaint{
      .list = list,
      .target = target,
      .regions = std::span<const render::PixelRect>{&whole, 1U},
  });
}
}
