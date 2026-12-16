#include "frame/display-list-builder.hxx"

#include "render/display-list.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <optional>
#include <tl/expected.hpp>

namespace nacar::frame
{
namespace
{
constexpr float FULL_OPACITY = 1.0F;
constexpr float HALF = 0.5F;

std::uint8_t scaleAlpha(std::uint8_t alpha, float opacity)
{
  return static_cast<std::uint8_t>(static_cast<float>(alpha) * opacity + HALF);
}

render::Color colorOf(scene::Color colour, float opacity)
{
  return render::Color{
      .red = colour.red,
      .green = colour.green,
      .blue = colour.blue,
      .alpha = scaleAlpha(colour.alpha, opacity),
  };
}

render::Box boxOf(const Frame& frame)
{
  return render::Box{
      .x = frame.x,
      .y = frame.y,
      .width = frame.width,
      .height = frame.height,
  };
}

render::Radii radiiOf(const std::optional<scene::Corners>& corners)
{
  if (!corners.has_value()) {
    return render::Radii{};
  }
  return render::Radii{
      .topLeft = corners->topLeft,
      .topRight = corners->topRight,
      .bottomRight = corners->bottomRight,
      .bottomLeft = corners->bottomLeft,
  };
}
}

Result<void> DisplayListBuilder::build(const scene::Scene& scene,
                                       const scene::Viewport& viewport)
{
  list_.order.clear();
  list_.rects.clear();
  list_.shadows.clear();
  list_.masks.clear();
  list_.stops.clear();
  counters_ = BuildCounters{};
  ancestors_.clear();

  const auto surface = Frame{
      .x = 0.0F,
      .y = 0.0F,
      .width = viewport.width,
      .height = viewport.height,
  };
  auto current = scene.root();
  while (true) {
    const auto info = scene.info(current);
    if (!info) {
      return tl::unexpected(info.error());
    }
    counters_.visited += 1;
    const auto inherited =
        ancestors_.empty() ? Inherited{.opacity = FULL_OPACITY, .clip = surface}
                           : ancestors_.back();
    const auto opacity =
        inherited.opacity * info->opacity.value_or(FULL_OPACITY);
    if (info->visible && opacity > 0.0F) {
      emit(*info, Inherited{.opacity = opacity, .clip = inherited.clip});
      if (info->firstChild.has_value()) {
        ancestors_.push_back(Inherited{
            .opacity = opacity,
            .clip = info->clipsChildren
                        ? scene::intersect(inherited.clip, info->bounds)
                        : inherited.clip,
        });
        current = *info->firstChild;
        continue;
      }
    }
    auto step = *info;
    while (!step.nextSibling.has_value()) {
      if (!step.parent.has_value()) {
        return {};
      }
      ancestors_.pop_back();
      const auto parent = scene.info(*step.parent);
      if (!parent) {
        return tl::unexpected(parent.error());
      }
      step = *parent;
    }
    current = *step.nextSibling;
  }
}

const render::DisplayList& DisplayListBuilder::list() const
{
  return list_;
}

const BuildCounters& DisplayListBuilder::counters() const
{
  return counters_;
}

void DisplayListBuilder::emit(const scene::NodeInfo& info,
                              const Inherited& context)
{
  if (scene::isEmpty(scene::intersect(info.bounds, context.clip))) {
    counters_.culled += 1;
    return;
  }
  if (info.kind == scene::NodeKind::text) {
    counters_.textSkipped += 1;
    return;
  }
  if (info.kind == scene::NodeKind::image) {
    counters_.imageSkipped += 1;
    return;
  }
  if (info.kind == scene::NodeKind::group && !info.fill.has_value() &&
      !info.border.has_value() && !info.corners.has_value()) {
    return;
  }
  auto rect = render::RectRecord{};
  rect.shape = render::RoundedRect{
      .box = boxOf(info.bounds),
      .radii = radiiOf(info.corners),
  };
  rect.fill = render::Fill{
      .color = colorOf(info.fill.value_or(scene::Color{}), context.opacity),
      .gradient = std::nullopt,
  };
  if (info.border.has_value()) {
    rect.borderWidth = info.border->width;
    rect.borderColor = colorOf(info.border->colour, context.opacity);
  }
  rect.clip = render::RoundedRect{
      .box = boxOf(context.clip),
      .radii = render::Radii{},
  };
  list_.rects.push_back(rect);
  list_.order.push_back(render::PrimitiveRef{
      .kind = render::PrimitiveKind::rect,
      .index = static_cast<std::uint32_t>(list_.rects.size() - 1U),
  });
  counters_.rects += 1;
}
}
