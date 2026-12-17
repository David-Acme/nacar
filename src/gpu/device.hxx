#pragma once

#include "base/memory/slot-map.hxx"
#include "gpu/rect-instance.hxx"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::gpu
{
inline constexpr std::size_t DEFAULT_UPLOAD_CAPACITY = std::size_t{2} << 20U;

template <typename Tag>
struct Handle
{
  memory::SlotHandle slot;

  friend bool operator==(const Handle&, const Handle&) = default;
};

struct BufferTag
{
};

struct TextureTag
{
};

struct PipelineTag
{
};

using BufferHandle = Handle<BufferTag>;
using TextureHandle = Handle<TextureTag>;
using PipelineHandle = Handle<PipelineTag>;

enum class PipelineKind : std::uint8_t
{
  rect,
  shadow,
};

struct Rgba
{
  float red = 0;
  float green = 0;
  float blue = 0;
  float alpha = 0;
};

struct DeviceParameters
{
  bool validation = false;
  std::size_t uploadCapacity = DEFAULT_UPLOAD_CAPACITY;
};

struct RectPassParameters
{
  TextureHandle target;
  PipelineHandle pipeline;
  BufferHandle instances;
  std::uint32_t count = 0;
  bool clear = true;
  Rgba clearColor = {};
};

struct DrawBatch
{
  PipelineHandle pipeline;
  BufferHandle instances;
  std::uint32_t first = 0;
  std::uint32_t count = 0;
};

struct DrawPassParameters
{
  TextureHandle target;
  BufferHandle stops;
  bool clear = true;
  Rgba clearColor = {};
  std::span<const DrawBatch> batches;
};

struct DeviceStatistics
{
  std::uint64_t uploads = 0;
  std::uint64_t passes = 0;
  std::uint64_t draws = 0;
};

class Device
{
public:
  static Result<Device> create(DeviceParameters parameters);

  Device(Device&& other) noexcept;
  Device& operator=(Device&& other) noexcept;
  Device(const Device&) = delete;
  Device& operator=(const Device&) = delete;
  ~Device();

  Result<BufferHandle> createBuffer(std::size_t bytes);
  Result<TextureHandle> createRenderTarget(std::uint32_t width,
                                           std::uint32_t height);
  Result<PipelineHandle> createPipeline(PipelineKind kind);

  Result<void> release(BufferHandle handle);
  Result<void> release(TextureHandle handle);
  Result<void> release(PipelineHandle handle);

  Result<void> beginFrame();
  Result<void> uploadRects(BufferHandle buffer,
                           std::span<const RectInstance> instances);
  Result<void> upload(BufferHandle buffer, std::span<const std::byte> bytes);
  Result<void> drawRects(const RectPassParameters& pass);
  Result<void> drawPass(const DrawPassParameters& pass);
  Result<void> endFrame();

  Result<void> readback(TextureHandle texture, std::span<std::uint8_t> pixels);

  DeviceStatistics statistics() const;

private:
  struct Impl;

  explicit Device(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};
}
