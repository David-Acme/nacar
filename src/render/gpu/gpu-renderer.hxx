#pragma once

#include "gpu/device.hxx"
#include "gpu/rect-instance.hxx"
#include "render/display-list.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace nacar::render_gpu
{
struct BufferSlot
{
  std::size_t recordBytes = 0;
  std::size_t capacity = 0;
  gpu::BufferHandle handle{};
};

struct RendererParts
{
  gpu::PipelineHandle rectPipeline;
  gpu::PipelineHandle shadowPipeline;
  BufferSlot rects;
  BufferSlot shadows;
  BufferSlot stops;
};

struct Run
{
  render::PrimitiveKind kind = render::PrimitiveKind::rect;
  std::uint32_t first = 0;
  std::uint32_t count = 0;
};

struct InstanceBatch
{
  std::vector<gpu::RectInstance> rects;
  std::vector<gpu::ShadowInstance> shadows;
  std::vector<gpu::GradientStopInstance> stops;
  std::vector<Run> runs;
};

Result<void> buildInstances(const render::DisplayList& list,
                            InstanceBatch& batch);

class Renderer
{
public:
  static Result<Renderer> create(gpu::Device& device);

  Renderer(Renderer&& other) noexcept = default;
  Renderer& operator=(Renderer&& other) noexcept = delete;
  Renderer(const Renderer&) = delete;
  Renderer& operator=(const Renderer&) = delete;
  ~Renderer() = default;

  Result<void> build(const render::DisplayList& list);
  Result<void> paint(const render::DisplayList& list,
                     gpu::TextureHandle target);

private:
  Renderer(gpu::Device& device, RendererParts parts);

  Result<void> reserve(BufferSlot& slot, std::size_t count);
  Result<void> drawFrame(gpu::TextureHandle target);

  gpu::Device& device_;
  gpu::PipelineHandle rectPipeline_;
  gpu::PipelineHandle shadowPipeline_;
  BufferSlot rects_;
  BufferSlot shadows_;
  BufferSlot stops_;
  InstanceBatch instances_;
  std::vector<gpu::DrawBatch> batches_;
};
}
