#include "render/validate.hxx"

#include "render/display-list.hxx"
#include "render/paint.hxx"
#include "render/render-errors.hxx"

#include <cmath>
#include <cstddef>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>

namespace nacar::render
{
namespace
{
constexpr std::size_t RGBA_BYTES = 4;

struct Site
{
  std::string_view kind;
  std::size_t index = 0;
};

std::string describe(const Site& site)
{
  return std::string{site.kind} + " " + std::to_string(site.index);
}

bool isFiniteBox(const Box& box)
{
  return std::isfinite(box.x) && std::isfinite(box.y) &&
         std::isfinite(box.width) && std::isfinite(box.height);
}

bool isFiniteRadii(const Radii& radii)
{
  return std::isfinite(radii.topLeft) && std::isfinite(radii.topRight) &&
         std::isfinite(radii.bottomRight) && std::isfinite(radii.bottomLeft);
}

bool isNegativeRadii(const Radii& radii)
{
  return radii.topLeft < 0.0F || radii.topRight < 0.0F ||
         radii.bottomRight < 0.0F || radii.bottomLeft < 0.0F;
}

Result<void> validateRoundedRect(const RoundedRect& rect, const Site& site)
{
  if (!isFiniteBox(rect.box) || !isFiniteRadii(rect.radii)) {
    return fail(render_errors::NON_FINITE, describe(site));
  }
  if (rect.box.width < 0.0F || rect.box.height < 0.0F) {
    return fail(render_errors::NEGATIVE_SIZE, describe(site));
  }
  if (isNegativeRadii(rect.radii)) {
    return fail(render_errors::NEGATIVE_RADIUS, describe(site));
  }
  return {};
}

struct ValidateGradientSpec
{
  const Gradient& gradient;
  std::span<const GradientStop> stops;
  const Site& site;
};

Result<void> validateGradient(ValidateGradientSpec spec)
{
  const auto [gradient, stops, site] = spec;
  if (gradient.kind != GradientKind::linear &&
      gradient.kind != GradientKind::radial &&
      gradient.kind != GradientKind::conic) {
    return fail(render_errors::INVALID_GRADIENT, describe(site));
  }
  const auto finitePoints =
      std::isfinite(gradient.start.x) && std::isfinite(gradient.start.y) &&
      std::isfinite(gradient.end.x) && std::isfinite(gradient.end.y);
  if (!finitePoints || !std::isfinite(gradient.radius) ||
      !std::isfinite(gradient.startTurn)) {
    return fail(render_errors::NON_FINITE, describe(site));
  }
  if (gradient.kind == GradientKind::linear) {
    const auto dx = gradient.end.x - gradient.start.x;
    const auto dy = gradient.end.y - gradient.start.y;
    if (!(dx * dx + dy * dy > 0.0F)) {
      return fail(render_errors::INVALID_GRADIENT, describe(site));
    }
  }
  if (gradient.kind == GradientKind::radial && !(gradient.radius > 0.0F)) {
    return fail(render_errors::INVALID_GRADIENT, describe(site));
  }
  if (gradient.stopCount < 2) {
    return fail(render_errors::TOO_FEW_STOPS, describe(site));
  }
  if (gradient.firstStop > stops.size() ||
      gradient.stopCount > stops.size() - gradient.firstStop) {
    return fail(render_errors::INVALID_REFERENCE, describe(site));
  }
  const auto range = stops.subspan(gradient.firstStop, gradient.stopCount);
  for (auto index = std::size_t{0}; index < range.size(); ++index) {
    const auto offset = range[index].offset;
    if (!std::isfinite(offset)) {
      return fail(render_errors::NON_FINITE, describe(site));
    }
    if (offset < 0.0F || offset > 1.0F) {
      return fail(render_errors::STOP_OUT_OF_RANGE, describe(site));
    }
    if (index > 0 && offset < range[index - 1].offset) {
      return fail(render_errors::UNSORTED_STOPS, describe(site));
    }
  }
  return {};
}

struct ValidateFillSpec
{
  const Fill& fill;
  std::span<const GradientStop> stops;
  const Site& site;
};

Result<void> validateFill(ValidateFillSpec spec)
{
  const auto [fill, stops, site] = spec;
  if (fill.gradient.has_value()) {
    return validateGradient(ValidateGradientSpec{.gradient = *fill.gradient,
                                                 .stops = stops,
                                                 .site = site});
  }
  return {};
}

struct ValidateRectSpec
{
  const RectRecord& rect;
  std::span<const GradientStop> stops;
  const Site& site;
};

Result<void> validateRect(ValidateRectSpec spec)
{
  const auto [rect, stops, site] = spec;
  if (auto check = validateRoundedRect(rect.shape, site); !check) {
    return check;
  }
  if (auto check = validateFill(
          ValidateFillSpec{.fill = rect.fill, .stops = stops, .site = site});
      !check) {
    return check;
  }
  if (!std::isfinite(rect.borderWidth)) {
    return fail(render_errors::NON_FINITE, describe(site));
  }
  if (rect.borderWidth < 0.0F) {
    return fail(render_errors::NEGATIVE_BORDER, describe(site));
  }
  return validateRoundedRect(rect.clip, site);
}

Result<void> validateShadow(const ShadowRecord& shadow, const Site& site)
{
  const auto shape = RoundedRect{
      .box = shadow.box,
      .radii =
          Radii{
              .topLeft = shadow.radius,
              .topRight = shadow.radius,
              .bottomRight = shadow.radius,
              .bottomLeft = shadow.radius,
          },
  };
  if (auto check = validateRoundedRect(shape, site); !check) {
    return check;
  }
  if (!std::isfinite(shadow.offset.x) || !std::isfinite(shadow.offset.y) ||
      !std::isfinite(shadow.spread)) {
    return fail(render_errors::NON_FINITE, describe(site));
  }
  if (!std::isfinite(shadow.blur)) {
    return fail(render_errors::NON_FINITE, describe(site));
  }
  if (shadow.blur < 0.0F) {
    return fail(render_errors::NEGATIVE_BLUR, describe(site));
  }
  return validateRoundedRect(shadow.clip, site);
}

bool spanReachesLastRow(const MaskRecord& mask)
{
  if (mask.width == 0 || mask.height == 0) {
    return true;
  }
  if (mask.alpha.size() < mask.width) {
    return false;
  }
  return static_cast<std::size_t>(mask.height - 1U) <=
         (mask.alpha.size() - mask.width) / mask.stride;
}

Result<void> validateMask(const MaskRecord& mask, const Site& site)
{
  if (mask.stride < mask.width || !spanReachesLastRow(mask)) {
    return fail(render_errors::INVALID_MASK, describe(site));
  }
  return validateRoundedRect(mask.clip, site);
}
}

Result<void> validateTarget(const Target& target)
{
  if (static_cast<std::size_t>(target.width) > target.stride / RGBA_BYTES) {
    return fail(render_errors::INVALID_TARGET, "stride is too small");
  }
  if (target.height != 0 &&
      target.stride > target.pixels.size() / target.height) {
    return fail(render_errors::INVALID_TARGET, "buffer is too small");
  }
  return {};
}

Result<void> validateDamage(std::span<const PixelRect> damage)
{
  for (auto index = std::size_t{0}; index < damage.size(); ++index) {
    if (damage[index].width < 0 || damage[index].height < 0) {
      return fail(render_errors::NEGATIVE_SIZE,
                  describe(Site{.kind = "damage", .index = index}));
    }
  }
  return {};
}

Result<void> validateList(const DisplayList& list)
{
  for (auto position = std::size_t{0}; position < list.order.size();
       ++position) {
    const auto ref = list.order[position];
    switch (ref.kind) {
      case PrimitiveKind::rect: {
        if (ref.index >= list.rects.size()) {
          return fail(render_errors::INVALID_REFERENCE,
                      describe(Site{.kind = "order", .index = position}));
        }
        const auto site = Site{.kind = "rect", .index = ref.index};
        if (auto check =
                validateRect(ValidateRectSpec{.rect = list.rects[ref.index],
                                              .stops = list.stops,
                                              .site = site});
            !check) {
          return check;
        }
        break;
      }
      case PrimitiveKind::shadow: {
        if (ref.index >= list.shadows.size()) {
          return fail(render_errors::INVALID_REFERENCE,
                      describe(Site{.kind = "order", .index = position}));
        }
        const auto site = Site{.kind = "shadow", .index = ref.index};
        if (auto check = validateShadow(list.shadows[ref.index], site);
            !check) {
          return check;
        }
        break;
      }
      case PrimitiveKind::mask: {
        if (ref.index >= list.masks.size()) {
          return fail(render_errors::INVALID_REFERENCE,
                      describe(Site{.kind = "order", .index = position}));
        }
        const auto site = Site{.kind = "mask", .index = ref.index};
        if (auto check = validateMask(list.masks[ref.index], site); !check) {
          return check;
        }
        break;
      }
      default: {
        return fail(render_errors::INVALID_REFERENCE,
                    describe(Site{.kind = "order", .index = position}));
      }
    }
  }
  return {};
}
}
