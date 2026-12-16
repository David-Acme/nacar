#include "render/paint.hxx"

#include "render/blend.hxx"
#include "render/display-list.hxx"
#include "render/gradient.hxx"
#include "render/shadow.hxx"
#include "render/shape.hxx"
#include "render/validate.hxx"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::render
{
namespace
{
constexpr double BOUNDS_LIMIT = 1.0e9;
constexpr double HALF = 0.5;
constexpr std::size_t RGBA_BYTES = 4;

struct PixelBox
{
  std::int64_t left = 0;
  std::int64_t top = 0;
  std::int64_t right = 0;
  std::int64_t bottom = 0;
};

struct Pixel
{
  std::int64_t x = 0;
  std::int64_t y = 0;
};

PixelBox intersect(const PixelBox& first, const PixelBox& second)
{
  return PixelBox{
      .left = std::max(first.left, second.left),
      .top = std::max(first.top, second.top),
      .right = std::min(first.right, second.right),
      .bottom = std::min(first.bottom, second.bottom),
  };
}

PixelBox boundsOf(double left, double top, double right, double bottom)
{
  const auto clamp = [](double value) {
    return std::min(std::max(value, -BOUNDS_LIMIT), BOUNDS_LIMIT);
  };
  return PixelBox{
      .left = static_cast<std::int64_t>(std::floor(clamp(left))),
      .top = static_cast<std::int64_t>(std::floor(clamp(top))),
      .right = static_cast<std::int64_t>(std::ceil(clamp(right))),
      .bottom = static_cast<std::int64_t>(std::ceil(clamp(bottom))),
  };
}

PixelBox pixelBoxOf(const PixelRect& rect)
{
  return PixelBox{
      .left = rect.x,
      .top = rect.y,
      .right = static_cast<std::int64_t>(rect.x) + rect.width,
      .bottom = static_cast<std::int64_t>(rect.y) + rect.height,
  };
}

PixelBox rectBounds(const RectRecord& rect)
{
  const auto& box = rect.shape.box;
  const auto left = static_cast<double>(box.x) - 1.0;
  const auto top = static_cast<double>(box.y) - 1.0;
  const auto right =
      static_cast<double>(box.x) + static_cast<double>(box.width) + 1.0;
  const auto bottom =
      static_cast<double>(box.y) + static_cast<double>(box.height) + 1.0;
  return boundsOf(left, top, right, bottom);
}

PixelBox shadowBounds(const ShadowRecord& shadow)
{
  const auto blur = static_cast<double>(shadow.blur);
  const auto margin = 2.0 * blur + 2.0;
  const auto spread = static_cast<double>(shadow.spread);
  const auto halfWidth =
      std::max(static_cast<double>(shadow.box.width) * HALF + spread, 0.0);
  const auto halfHeight =
      std::max(static_cast<double>(shadow.box.height) * HALF + spread, 0.0);
  const auto centerX = static_cast<double>(shadow.box.x) +
                       static_cast<double>(shadow.box.width) * HALF +
                       static_cast<double>(shadow.offset.x);
  const auto centerY = static_cast<double>(shadow.box.y) +
                       static_cast<double>(shadow.box.height) * HALF +
                       static_cast<double>(shadow.offset.y);
  return boundsOf(centerX - halfWidth - margin, centerY - halfHeight - margin,
                  centerX + halfWidth + margin, centerY + halfHeight + margin);
}

PixelBox maskBounds(const MaskRecord& mask)
{
  return PixelBox{
      .left = mask.x,
      .top = mask.y,
      .right = static_cast<std::int64_t>(mask.x) +
               static_cast<std::int64_t>(mask.width),
      .bottom = static_cast<std::int64_t>(mask.y) +
                static_cast<std::int64_t>(mask.height),
  };
}

PixelBox primitiveBounds(const DisplayList& list, const PrimitiveRef& ref)
{
  switch (ref.kind) {
    case PrimitiveKind::rect:
      return rectBounds(list.rects[ref.index]);
    case PrimitiveKind::shadow:
      return shadowBounds(list.shadows[ref.index]);
    case PrimitiveKind::mask:
      return maskBounds(list.masks[ref.index]);
  }
  return PixelBox{};
}

Point centreOf(Pixel pixel)
{
  return Point{
      .x = static_cast<float>(pixel.x) + 0.5F,
      .y = static_cast<float>(pixel.y) + 0.5F,
  };
}

bool isCoveredEarlier(std::span<const PixelRect> earlier, Pixel pixel)
{
  return std::ranges::any_of(earlier, [pixel](const PixelRect& rect) {
    return pixel.x >= rect.x &&
           pixel.x < static_cast<std::int64_t>(rect.x) + rect.width &&
           pixel.y >= rect.y &&
           pixel.y < static_cast<std::int64_t>(rect.y) + rect.height;
  });
}

struct Painter
{
  const DisplayList& list;
  std::span<std::byte> pixels;
  std::size_t stride = 0;

  std::byte* destination(Pixel pixel) const
  {
    const auto offset = static_cast<std::size_t>(pixel.y) * stride +
                        static_cast<std::size_t>(pixel.x) * RGBA_BYTES;
    return &pixels[offset];
  }

  void blendRect(const RectRecord& rect, Pixel pixel) const
  {
    const auto point = centreOf(pixel);
    const auto clip = byteFromUnit(roundedRectCoverage(rect.clip, point));
    const auto outer = roundedRectCoverage(rect.shape, point);
    const auto shapeByte = multiplyCoverage(byteFromUnit(outer), clip);
    const auto fill = rect.fill.gradient.has_value()
                          ? sampleGradient(GradientSample{
                                .gradient = *rect.fill.gradient,
                                .stops = list.stops,
                                .point = point,
                            })
                          : premultiply(rect.fill.color);
    composeOver(destination(pixel), scale(fill, shapeByte));
    if (rect.borderWidth > 0.0F && rect.borderColor.alpha > 0) {
      const auto inner =
          roundedRectCoverage(insetRoundedRect(rect.shape, rect.borderWidth),
                              point);
      const auto ringByte =
          multiplyCoverage(byteFromUnit(std::max(outer - inner, 0.0)), clip);
      composeOver(destination(pixel),
                  scale(premultiply(rect.borderColor), ringByte));
    }
  }

  void blendShadow(const ShadowRecord& shadow, Pixel pixel) const
  {
    const auto point = centreOf(pixel);
    const auto clip = byteFromUnit(roundedRectCoverage(shadow.clip, point));
    const auto shadowByte = byteFromUnit(shadowCoverage(shadow, point));
    const auto coverage = multiplyCoverage(shadowByte, clip);
    composeOver(destination(pixel), scale(premultiply(shadow.color), coverage));
  }

  void blendMask(const MaskRecord& mask, Pixel pixel) const
  {
    const auto point = centreOf(pixel);
    const auto clip = byteFromUnit(roundedRectCoverage(mask.clip, point));
    const auto row = static_cast<std::size_t>(pixel.y - mask.y);
    const auto column = static_cast<std::size_t>(pixel.x - mask.x);
    const auto texel = mask.alpha[row * mask.stride + column];
    const auto coverage = multiplyCoverage(texel, clip);
    composeOver(destination(pixel), scale(premultiply(mask.color), coverage));
  }

  void blendPrimitive(const PrimitiveRef& ref, Pixel pixel) const
  {
    switch (ref.kind) {
      case PrimitiveKind::rect:
        blendRect(list.rects[ref.index], pixel);
        return;
      case PrimitiveKind::shadow:
        blendShadow(list.shadows[ref.index], pixel);
        return;
      case PrimitiveKind::mask:
        blendMask(list.masks[ref.index], pixel);
        return;
    }
  }
};
}

Result<void> paint(const PaintRequest& request)
{
  if (auto check = validateTarget(request.target); !check) {
    return check;
  }
  if (auto check = validateDamage(request.damage); !check) {
    return check;
  }
  if (auto check = validateList(request.list); !check) {
    return check;
  }
  const auto target = PixelBox{
      .left = 0,
      .top = 0,
      .right = static_cast<std::int64_t>(request.target.width),
      .bottom = static_cast<std::int64_t>(request.target.height),
  };
  const auto painter = Painter{
      .list = request.list,
      .pixels = request.target.pixels,
      .stride = request.target.stride,
  };
  for (auto index = std::size_t{0}; index < request.damage.size(); ++index) {
    const auto area = intersect(target, pixelBoxOf(request.damage[index]));
    const auto earlier = request.damage.first(index);
    for (const auto& ref : request.list.order) {
      const auto box = intersect(area, primitiveBounds(request.list, ref));
      for (auto y = box.top; y < box.bottom; ++y) {
        for (auto x = box.left; x < box.right; ++x) {
          const auto pixel = Pixel{.x = x, .y = y};
          if (!isCoveredEarlier(earlier, pixel)) {
            painter.blendPrimitive(ref, pixel);
          }
        }
      }
    }
  }
  return {};
}
}
