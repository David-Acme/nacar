#include "render/gpu/gpu-renderer.hxx"

#include "gpu/device.hxx"
#include "gpu/rect-instance.hxx"
#include "render/display-list.hxx"
#include "render/gpu/gpu-renderer-errors.hxx"
#include "render/shadow.hxx"
#include "render/validate.hxx"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <tl/expected.hpp>

namespace nacar::render_gpu
{
namespace
{
constexpr double BOUNDS_LIMIT = 1.0e9;
constexpr float LEVELS = 255.0F;

gpu::Float4 unitColour(render::Color colour)
{
  return gpu::Float4{
      .x = static_cast<float>(colour.red) / LEVELS,
      .y = static_cast<float>(colour.green) / LEVELS,
      .z = static_cast<float>(colour.blue) / LEVELS,
      .w = static_cast<float>(colour.alpha) / LEVELS,
  };
}

gpu::Float4 boxOf(render::Box box)
{
  return gpu::Float4{.x = box.x, .y = box.y, .z = box.width, .w = box.height};
}

gpu::Float4 radiiOf(render::Radii radii)
{
  return gpu::Float4{
      .x = radii.topLeft,
      .y = radii.topRight,
      .z = radii.bottomRight,
      .w = radii.bottomLeft,
  };
}

gpu::GradientKindCode kindCodeOf(render::GradientKind kind)
{
  switch (kind) {
    case render::GradientKind::linear:
      return gpu::GradientKindCode::linear;
    case render::GradientKind::radial:
      return gpu::GradientKindCode::radial;
    case render::GradientKind::conic:
      return gpu::GradientKindCode::conic;
  }
  return gpu::GradientKindCode::solid;
}

gpu::RectInstance rectInstance(const render::RectRecord& rect)
{
  auto instance = gpu::RectInstance{
      .box = boxOf(rect.shape.box),
      .radii = radiiOf(rect.shape.radii),
      .fill = unitColour(rect.fill.color),
      .border = unitColour(rect.borderColor),
      .clip = boxOf(rect.clip.box),
      .clipRadii = radiiOf(rect.clip.radii),
      .params = gpu::Float4{.x = rect.borderWidth},
      .gradient = gpu::Float4{},
      .gradientRange = gpu::Uint4{},
  };
  if (rect.fill.gradient.has_value()) {
    const auto& gradient = *rect.fill.gradient;
    instance.params.y = gradient.radius;
    instance.params.z = gradient.startTurn;
    instance.gradient = gpu::Float4{
        .x = gradient.start.x,
        .y = gradient.start.y,
        .z = gradient.end.x,
        .w = gradient.end.y,
    };
    instance.gradientRange = gpu::Uint4{
        .x = static_cast<std::uint32_t>(kindCodeOf(gradient.kind)),
        .y = gradient.firstStop,
        .z = gradient.stopCount,
    };
  }
  return instance;
}

double floorBound(double value)
{
  return std::floor(std::clamp(value, -BOUNDS_LIMIT, BOUNDS_LIMIT));
}

double ceilBound(double value)
{
  return std::ceil(std::clamp(value, -BOUNDS_LIMIT, BOUNDS_LIMIT));
}

gpu::Float4 pixelReach(const render::ShadowRecord& shadow)
{
  const auto reach = render::shadowReach(shadow);
  if (reach.left > reach.right) {
    return gpu::Float4{};
  }
  return gpu::Float4{
      .x = static_cast<float>(floorBound(reach.left - 1.0)),
      .y = static_cast<float>(floorBound(reach.top - 1.0)),
      .z = static_cast<float>(ceilBound(reach.right + 1.0)),
      .w = static_cast<float>(ceilBound(reach.bottom + 1.0)),
  };
}

gpu::ShadowInstance shadowInstance(const render::ShadowRecord& shadow)
{
  return gpu::ShadowInstance{
      .box = boxOf(shadow.box),
      .radius = gpu::Float4{.x = shadow.radius},
      .color = unitColour(shadow.color),
      .clip = boxOf(shadow.clip.box),
      .clipRadii = radiiOf(shadow.clip.radii),
      .params =
          gpu::Float4{
              .x = shadow.blur,
              .y = shadow.spread,
              .z = shadow.offset.x,
              .w = shadow.offset.y,
          },
      .reach = pixelReach(shadow),
  };
}

gpu::GradientStopInstance stopInstance(const render::GradientStop& stop)
{
  return gpu::GradientStopInstance{
      .color = unitColour(stop.color),
      .offset = gpu::Float4{.x = stop.offset},
  };
}
}

Result<Renderer> Renderer::create(gpu::Device& device)
{
  auto rect = device.createPipeline(gpu::PipelineKind::rect);
  if (!rect) {
    return tl::unexpected<Error>{rect.error()};
  }
  auto shadow = device.createPipeline(gpu::PipelineKind::shadow);
  if (!shadow) {
    return tl::unexpected<Error>{shadow.error()};
  }
  auto renderer = Renderer{
      device,
      RendererParts{
          .rectPipeline = *rect,
          .shadowPipeline = *shadow,
          .rects = BufferSlot{.recordBytes = sizeof(gpu::RectInstance)},
          .shadows = BufferSlot{.recordBytes = sizeof(gpu::ShadowInstance)},
          .stops = BufferSlot{.recordBytes = sizeof(gpu::GradientStopInstance)},
      },
  };
  if (auto reserved = renderer.reserve(renderer.stops_, 1); !reserved) {
    return tl::unexpected<Error>{reserved.error()};
  }
  return renderer;
}

Renderer::Renderer(gpu::Device& device, RendererParts parts)
    : device_{device}, rectPipeline_{parts.rectPipeline},
      shadowPipeline_{parts.shadowPipeline}, rects_{parts.rects},
      shadows_{parts.shadows}, stops_{parts.stops}
{
}

Result<void> Renderer::reserve(BufferSlot& slot, std::size_t count)
{
  if (count <= slot.capacity) {
    return {};
  }
  const auto capacity =
      std::max({count, std::size_t{1}, std::size_t{2} * slot.capacity});
  auto created = device_.createBuffer(capacity * slot.recordBytes);
  if (!created) {
    return tl::unexpected<Error>{created.error()};
  }
  if (slot.handle != gpu::BufferHandle{}) {
    if (auto released = device_.release(slot.handle); !released) {
      return released;
    }
  }
  slot.handle = *created;
  slot.capacity = capacity;
  return {};
}

Result<void> buildInstances(const render::DisplayList& list,
                            InstanceBatch& batch)
{
  if (auto valid = render::validateList(list); !valid) {
    return valid;
  }
  batch.rects.clear();
  batch.shadows.clear();
  batch.stops.clear();
  batch.runs.clear();
  for (const auto& stop : list.stops) {
    batch.stops.push_back(stopInstance(stop));
  }
  for (const auto& ref : list.order) {
    if (ref.kind == render::PrimitiveKind::mask) {
      return fail(render_gpu_errors::MASK_UNSUPPORTED);
    }
    const auto isRect = ref.kind == render::PrimitiveKind::rect;
    if (batch.runs.empty() || batch.runs.back().kind != ref.kind) {
      batch.runs.push_back(Run{
          .kind = ref.kind,
          .first = static_cast<std::uint32_t>(isRect ? batch.rects.size()
                                                     : batch.shadows.size()),
          .count = 0,
      });
    }
    if (isRect) {
      batch.rects.push_back(rectInstance(list.rects[ref.index]));
    }
    else {
      batch.shadows.push_back(shadowInstance(list.shadows[ref.index]));
    }
    ++batch.runs.back().count;
  }
  return {};
}

Result<void> Renderer::build(const render::DisplayList& list)
{
  if (auto built = buildInstances(list, instances_); !built) {
    return built;
  }
  if (auto reserved = reserve(rects_, instances_.rects.size()); !reserved) {
    return reserved;
  }
  if (auto reserved = reserve(shadows_, instances_.shadows.size()); !reserved) {
    return reserved;
  }
  if (auto reserved = reserve(stops_, instances_.stops.size()); !reserved) {
    return reserved;
  }
  batches_.clear();
  for (const auto& run : instances_.runs) {
    const auto isRect = run.kind == render::PrimitiveKind::rect;
    batches_.push_back(gpu::DrawBatch{
        .pipeline = isRect ? rectPipeline_ : shadowPipeline_,
        .instances = isRect ? rects_.handle : shadows_.handle,
        .first = run.first,
        .count = run.count,
    });
  }
  return {};
}

Result<void> Renderer::paint(const render::DisplayList& list,
                             gpu::TextureHandle target)
{
  if (auto built = build(list); !built) {
    return built;
  }
  return drawFrame(target);
}

Result<void> Renderer::drawFrame(gpu::TextureHandle target)
{
  if (auto began = device_.beginFrame(); !began) {
    return began;
  }
  auto drawn = [this, target]() -> Result<void> {
    if (!instances_.rects.empty()) {
      if (auto uploaded =
              device_.upload(rects_.handle,
                             std::as_bytes(std::span{instances_.rects}));
          !uploaded) {
        return uploaded;
      }
    }
    if (!instances_.shadows.empty()) {
      if (auto uploaded =
              device_.upload(shadows_.handle,
                             std::as_bytes(std::span{instances_.shadows}));
          !uploaded) {
        return uploaded;
      }
    }
    if (!instances_.stops.empty()) {
      if (auto uploaded =
              device_.upload(stops_.handle,
                             std::as_bytes(std::span{instances_.stops}));
          !uploaded) {
        return uploaded;
      }
    }
    return device_.drawPass(gpu::DrawPassParameters{
        .target = target,
        .stops = stops_.handle,
        .clear = true,
        .clearColor = gpu::Rgba{},
        .batches = batches_,
    });
  }();
  auto ended = device_.endFrame();
  if (!drawn) {
    return drawn;
  }
  return ended;
}
}
