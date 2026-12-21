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
constexpr double CLIP_MARGIN = 1.0;
constexpr double SPAN_MARGIN = 1.0;
constexpr std::size_t RGBA_BYTES = 4;
constexpr std::uint8_t FULL_COVERAGE = 255;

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

struct BoundsSpec
{
  double left = 0.0;
  double top = 0.0;
  double right = 0.0;
  double bottom = 0.0;
};

PixelBox boundsOf(BoundsSpec spec)
{
  const auto [left, top, right, bottom] = spec;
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
  return boundsOf(
      BoundsSpec{.left = left, .top = top, .right = right, .bottom = bottom});
}

PixelBox shadowBounds(const ShadowRecord& shadow)
{
  const auto reach = shadowReach(shadow);
  if (reach.left > reach.right) {
    return PixelBox{};
  }
  return boundsOf(BoundsSpec{.left = reach.left - 1.0,
                             .top = reach.top - 1.0,
                             .right = reach.right + 1.0,
                             .bottom = reach.bottom + 1.0});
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

RoundedRect clipOf(const DisplayList& list, const PrimitiveRef& ref)
{
  switch (ref.kind) {
    case PrimitiveKind::rect:
      return list.rects[ref.index].clip;
    case PrimitiveKind::shadow:
      return list.shadows[ref.index].clip;
    case PrimitiveKind::mask:
      return list.masks[ref.index].clip;
  }
  return RoundedRect{};
}

PixelBox clipBoundsOf(const RoundedRect& clip)
{
  const auto& box = clip.box;
  return boundsOf(
      BoundsSpec{.left = static_cast<double>(box.x) - CLIP_MARGIN,
                 .top = static_cast<double>(box.y) - CLIP_MARGIN,
                 .right = static_cast<double>(box.x) +
                          static_cast<double>(box.width) + CLIP_MARGIN,
                 .bottom = static_cast<double>(box.y) +
                           static_cast<double>(box.height) + CLIP_MARGIN});
}

struct Span
{
  std::int64_t first = 0;
  std::int64_t last = 0;

  bool contains(std::int64_t x) const { return x >= first && x < last; }
};

Span intersectSpan(const Span& first, const Span& second)
{
  return Span{
      .first = std::max(first.first, second.first),
      .last = std::min(first.last, second.last),
  };
}

struct SideExtentSpec
{
  const PreparedRect& shape;
  double towardCorner = 0.0;
  double radius = 0.0;
};

double sideExtent(SideExtentSpec spec)
{
  const auto [shape, towardCorner, radius] = spec;
  const auto corner = towardCorner - (shape.halfHeight - radius);
  if (corner <= 0.0) {
    return shape.halfWidth - SPAN_MARGIN;
  }
  const auto reach = radius - SPAN_MARGIN;
  return shape.halfWidth - radius +
         std::sqrt(std::max(reach * reach - corner * corner, 0.0));
}

Span deepSpan(const PreparedRect& shape, std::int64_t y)
{
  const auto offsetY = static_cast<double>(y) + HALF - shape.centerY;
  const auto magnitudeY = std::fabs(offsetY);
  if (shape.degenerate || magnitudeY > shape.halfHeight - SPAN_MARGIN) {
    return Span{};
  }
  const auto left =
      std::min(sideExtent(SideExtentSpec{.shape = shape,
                                         .towardCorner = -offsetY,
                                         .radius = shape.topLeft}),
               sideExtent(SideExtentSpec{.shape = shape,
                                         .towardCorner = offsetY,
                                         .radius = shape.bottomLeft}));
  const auto right =
      std::min(sideExtent(SideExtentSpec{.shape = shape,
                                         .towardCorner = -offsetY,
                                         .radius = shape.topRight}),
               sideExtent(SideExtentSpec{.shape = shape,
                                         .towardCorner = offsetY,
                                         .radius = shape.bottomRight}));
  return Span{
      .first =
          static_cast<std::int64_t>(std::ceil(shape.centerX - left - HALF)),
      .last =
          static_cast<std::int64_t>(std::floor(shape.centerX + right - HALF)) +
          1,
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
  std::span<std::byte> pixels;
  std::size_t stride = 0;
  std::span<const PixelRect> earlier;
  std::span<const GradientStop> stops;

  std::byte* destination(Pixel pixel) const
  {
    const auto offset = static_cast<std::size_t>(pixel.y) * stride +
                        static_cast<std::size_t>(pixel.x) * RGBA_BYTES;
    return &pixels[offset];
  }

  bool covered(Pixel pixel) const
  {
    return !earlier.empty() && isCoveredEarlier(earlier, pixel);
  }
};

struct PaintRectSpec
{
  const Painter& painter;
  const RectRecord& rect;
  PixelBox area;
};

void paintRect(PaintRectSpec spec)
{
  const auto [painter, rect, area] = spec;
  const auto fitted = fitRadii(rect.shape);
  const auto shape = prepare(fitted);
  const auto clip = prepare(fitRadii(rect.clip));
  const auto inner = prepare(insetRoundedRect(fitted, rect.borderWidth));
  const auto bordered = rect.borderWidth > 0.0F && rect.borderColor.alpha > 0;
  const auto border = premultiply(rect.borderColor);
  const auto solid = premultiply(rect.fill.color);
  for (auto y = area.top; y < area.bottom; ++y) {
    const auto clipDeep = deepSpan(clip, y);
    auto deep = intersectSpan(deepSpan(shape, y), clipDeep);
    if (bordered) {
      deep = intersectSpan(deep, deepSpan(inner, y));
    }
    for (auto x = area.left; x < area.right; ++x) {
      const auto pixel = Pixel{.x = x, .y = y};
      if (painter.covered(pixel)) {
        continue;
      }
      const auto point = pixelCentre(x, y);
      const auto fill = rect.fill.gradient.has_value()
                            ? sampleGradient(GradientSample{
                                  .gradient = *rect.fill.gradient,
                                  .stops = painter.stops,
                                  .point = point,
                              })
                            : solid;
      if (deep.contains(x)) {
        composeOver(painter.destination(pixel), fill);
        continue;
      }
      const auto clipByte = clipDeep.contains(x)
                                ? FULL_COVERAGE
                                : byteFromUnit(coverageAt(clip, point));
      if (clipByte == 0) {
        continue;
      }
      const auto outer = coverageAt(shape, point);
      const auto shapeByte = multiplyCoverage(byteFromUnit(outer), clipByte);
      if (shapeByte != 0) {
        composeOver(painter.destination(pixel), scale(fill, shapeByte));
      }
      if (bordered) {
        const auto ring = std::max(outer - coverageAt(inner, point), 0.0);
        const auto ringByte = multiplyCoverage(byteFromUnit(ring), clipByte);
        if (ringByte != 0) {
          composeOver(painter.destination(pixel), scale(border, ringByte));
        }
      }
    }
  }
}

struct PaintShadowSpec
{
  const Painter& painter;
  const ShadowRecord& shadow;
  PixelBox area;
};

void paintShadow(PaintShadowSpec spec)
{
  const auto [painter, shadow, area] = spec;
  const auto clip = prepare(fitRadii(shadow.clip));
  const auto colour = premultiply(shadow.color);
  const auto strip = static_cast<std::int64_t>(SHADOW_STRIP_COLUMNS);
  for (auto left = area.left; left < area.right; left += strip) {
    const auto count =
        static_cast<std::size_t>(std::min(area.right - left, strip));
    const auto shadowStrip =
        ShadowStrip(shadow, ShadowColumns{.first = left, .count = count});
    for (auto y = area.top; y < area.bottom; ++y) {
      const auto row = shadowStrip.rowAt(y);
      if (row.step == 0.0) {
        continue;
      }
      const auto deep = deepSpan(clip, y);
      for (auto column = std::size_t{0}; column < count; ++column) {
        const auto x = left + static_cast<std::int64_t>(column);
        const auto pixel = Pixel{.x = x, .y = y};
        if (painter.covered(pixel)) {
          continue;
        }
        const auto point = pixelCentre(x, y);
        const auto clipByte = deep.contains(x)
                                  ? FULL_COVERAGE
                                  : byteFromUnit(coverageAt(clip, point));
        if (clipByte == 0) {
          continue;
        }
        const auto shadowByte = byteFromUnit(
            shadowStrip.coverage(row, ShadowPixel{.column = column,
                                                  .point = point}));
        const auto coverage = multiplyCoverage(shadowByte, clipByte);
        if (coverage != 0) {
          composeOver(painter.destination(pixel), scale(colour, coverage));
        }
      }
    }
  }
}

struct PaintMaskSpec
{
  const Painter& painter;
  const MaskRecord& mask;
  PixelBox area;
};

void paintMask(PaintMaskSpec spec)
{
  const auto [painter, mask, area] = spec;
  const auto clip = prepare(fitRadii(mask.clip));
  const auto colour = premultiply(mask.color);
  for (auto y = area.top; y < area.bottom; ++y) {
    for (auto x = area.left; x < area.right; ++x) {
      const auto pixel = Pixel{.x = x, .y = y};
      if (painter.covered(pixel)) {
        continue;
      }
      const auto clipByte = byteFromUnit(coverageAt(clip, pixelCentre(x, y)));
      if (clipByte == 0) {
        continue;
      }
      const auto row = static_cast<std::size_t>(y - mask.y);
      const auto column = static_cast<std::size_t>(x - mask.x);
      const auto texel = mask.alpha[row * mask.stride + column];
      const auto coverage = multiplyCoverage(texel, clipByte);
      if (coverage != 0) {
        composeOver(painter.destination(pixel), scale(colour, coverage));
      }
    }
  }
}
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
  for (auto index = std::size_t{0}; index < request.damage.size(); ++index) {
    const auto area = intersect(target, pixelBoxOf(request.damage[index]));
    const auto painter = Painter{
        .pixels = request.target.pixels,
        .stride = request.target.stride,
        .earlier = request.damage.first(index),
        .stops = request.list.stops,
    };
    for (const auto& ref : request.list.order) {
      const auto bounds =
          intersect(intersect(area, primitiveBounds(request.list, ref)),
                    clipBoundsOf(clipOf(request.list, ref)));
      switch (ref.kind) {
        case PrimitiveKind::rect:
          paintRect(PaintRectSpec{.painter = painter,
                                  .rect = request.list.rects[ref.index],
                                  .area = bounds});
          break;
        case PrimitiveKind::shadow:
          paintShadow(PaintShadowSpec{.painter = painter,
                                      .shadow = request.list.shadows[ref.index],
                                      .area = bounds});
          break;
        case PrimitiveKind::mask:
          paintMask(PaintMaskSpec{.painter = painter,
                                  .mask = request.list.masks[ref.index],
                                  .area = bounds});
          break;
      }
    }
  }
  return {};
}
}
