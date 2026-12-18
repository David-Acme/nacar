#include "gpu/device.hxx"

#include "base/memory/slot-map.hxx"
#include "gpu/gpu-errors.hxx"
#include "gpu/headless-video.hxx"
#include "gpu/rect-instance.hxx"
#include "gpu/shader-format.hxx"
#include "gpuShaders.hxx"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_stdinc.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::gpu
{
namespace
{
constexpr std::size_t FRAMES_IN_FLIGHT = 2;
constexpr std::size_t BYTES_PER_PIXEL = 4;
constexpr std::size_t UPLOAD_ALIGNMENT = 16;
constexpr std::uint32_t VERTICES_PER_RECT = 6;
constexpr const char* VERTEX_ENTRY = "vertexMain";
constexpr const char* FRAGMENT_ENTRY = "fragmentMain";
constexpr std::size_t PLACEHOLDER_STOP_COUNT = 1;
constexpr std::size_t MAX_SDL_BYTES = std::numeric_limits<Uint32>::max();
constexpr Uint32 VULKAN_API_VERSION_1_1 = (1U << 22U) | (1U << 12U);

struct BufferRecord
{
  SDL_GPUBuffer* buffer = nullptr;
  std::size_t bytes = 0;
};

struct TextureRecord
{
  SDL_GPUTexture* texture = nullptr;
  SDL_GPUTransferBuffer* download = nullptr;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
};

struct PipelineRecord
{
  SDL_GPUGraphicsPipeline* pipeline = nullptr;
  PipelineKind kind = PipelineKind::rect;
};

struct ShaderView
{
  std::array<float, 4> viewport{};
  std::array<std::uint32_t, 4> batch{};
};

struct Frame
{
  SDL_GPUTransferBuffer* upload = nullptr;
  std::size_t uploadUsed = 0;
  SDL_GPUFence* fence = nullptr;
};

std::size_t alignUp(std::size_t value, std::size_t alignment)
{
  return (value + alignment - 1) / alignment * alignment;
}

std::size_t instanceBytes(PipelineKind kind)
{
  return kind == PipelineKind::rect ? sizeof(RectInstance)
                                    : sizeof(ShadowInstance);
}

}

struct Device::Impl
{
  bool videoStarted = false;
  SDL_GPUDevice* device = nullptr;
  SDL_GPUShaderFormat shaderFormat = SDL_GPU_SHADERFORMAT_INVALID;
  std::size_t uploadCapacity = 0;
  std::vector<Frame> frames = std::vector<Frame>(FRAMES_IN_FLIGHT);
  std::size_t frameIndex = 0;
  SDL_GPUCommandBuffer* commands = nullptr;
  memory::SlotMap<BufferRecord> buffers;
  memory::SlotMap<TextureRecord> textures;
  memory::SlotMap<PipelineRecord> pipelines;
  BufferHandle placeholderStops;
  DeviceStatistics statistics;

  ~Impl()
  {
    if (device == nullptr) {
      if (videoStarted) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
      }
      return;
    }
    if (commands != nullptr) {
      SDL_CancelGPUCommandBuffer(commands);
    }
    SDL_WaitForGPUIdle(device);
    for (const auto& frame : frames) {
      if (frame.fence != nullptr) {
        SDL_ReleaseGPUFence(device, frame.fence);
      }
      if (frame.upload != nullptr) {
        SDL_ReleaseGPUTransferBuffer(device, frame.upload);
      }
    }
    buffers.forEach([this](memory::SlotHandle, const BufferRecord& record) {
      SDL_ReleaseGPUBuffer(device, record.buffer);
    });
    textures.forEach([this](memory::SlotHandle, const TextureRecord& record) {
      SDL_ReleaseGPUTexture(device, record.texture);
      if (record.download != nullptr) {
        SDL_ReleaseGPUTransferBuffer(device, record.download);
      }
    });
    pipelines.forEach([this](memory::SlotHandle, const PipelineRecord& record) {
      SDL_ReleaseGPUGraphicsPipeline(device, record.pipeline);
    });
    SDL_DestroyGPUDevice(device);
    if (videoStarted) {
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
  }

  Impl() = default;
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  Impl(Impl&&) = delete;
  Impl& operator=(Impl&&) = delete;

  Frame& currentFrame() { return frames[frameIndex % FRAMES_IN_FLIGHT]; }

  Result<void> waitForSlot(Frame& frame) const
  {
    if (frame.fence == nullptr) {
      return {};
    }
    if (!SDL_WaitForGPUFences(device, true, &frame.fence, 1)) {
      return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
    }
    SDL_ReleaseGPUFence(device, frame.fence);
    frame.fence = nullptr;
    return {};
  }
};

Result<Device> Device::create(DeviceParameters parameters)
{
  if (parameters.uploadCapacity > MAX_SDL_BYTES) {
    return fail(gpu_errors::INVALID_SIZE);
  }
  auto impl = std::make_unique<Impl>();
  const auto embedded =
      embeddedShaderFormats(nacar::gpu::shaders::gpuShaders());
  if (embedded == SDL_GPU_SHADERFORMAT_INVALID) {
    return fail(gpu_errors::SHADER_UNAVAILABLE,
                "no shader format is embedded for this platform");
  }
  if (!SDL_WasInit(SDL_INIT_VIDEO)) {
    requestHeadlessVideo();
  }
  impl->videoStarted = SDL_InitSubSystem(SDL_INIT_VIDEO);
  releaseHeadlessVideoRequest();
  if (!impl->videoStarted) {
    return fail(gpu_errors::DEVICE_UNAVAILABLE, SDL_GetError());
  }
  const auto properties = SDL_CreateProperties();
  if (properties == 0) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  SDL_SetBooleanProperty(properties,
                         SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN,
                         (embedded & SDL_GPU_SHADERFORMAT_SPIRV) != 0);
  SDL_SetBooleanProperty(properties,
                         SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXIL_BOOLEAN,
                         (embedded & SDL_GPU_SHADERFORMAT_DXIL) != 0);
  SDL_SetBooleanProperty(properties,
                         SDL_PROP_GPU_DEVICE_CREATE_SHADERS_METALLIB_BOOLEAN,
                         (embedded & SDL_GPU_SHADERFORMAT_METALLIB) != 0);
  SDL_SetBooleanProperty(properties,
                         SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN,
                         parameters.validation);
  auto vulkanOptions =
      SDL_GPUVulkanOptions{.vulkan_api_version = VULKAN_API_VERSION_1_1,
                           .feature_list = nullptr,
                           .vulkan_10_physical_device_features = nullptr,
                           .device_extension_count = 0,
                           .device_extension_names = nullptr,
                           .instance_extension_count = 0,
                           .instance_extension_names = nullptr};
  SDL_SetPointerProperty(properties,
                         SDL_PROP_GPU_DEVICE_CREATE_VULKAN_OPTIONS_POINTER,
                         &vulkanOptions);
  impl->device = SDL_CreateGPUDeviceWithProperties(properties);
  SDL_DestroyProperties(properties);
  if (impl->device == nullptr) {
    return fail(gpu_errors::DEVICE_UNAVAILABLE, SDL_GetError());
  }
  auto chosen =
      chooseShaderFormat(embedded, SDL_GetGPUShaderFormats(impl->device));
  if (!chosen) {
    return tl::unexpected<Error>{chosen.error()};
  }
  impl->shaderFormat = *chosen;

  impl->uploadCapacity = parameters.uploadCapacity;
  for (auto& frame : impl->frames) {
    const auto info = SDL_GPUTransferBufferCreateInfo{
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = static_cast<Uint32>(parameters.uploadCapacity),
        .props = 0,
    };
    frame.upload = SDL_CreateGPUTransferBuffer(impl->device, &info);
    if (frame.upload == nullptr) {
      return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
    }
  }
  auto device = Device{std::move(impl)};
  auto placeholder = device.createBuffer(PLACEHOLDER_STOP_COUNT *
                                         sizeof(GradientStopInstance));
  if (!placeholder) {
    return tl::unexpected<Error>{placeholder.error()};
  }
  device.impl_->placeholderStops = *placeholder;
  return device;
}

Device::Device(std::unique_ptr<Impl> impl) : impl_{std::move(impl)} {}

Device::Device(Device&& other) noexcept = default;

Device& Device::operator=(Device&& other) noexcept = default;

Device::~Device() = default;

Result<BufferHandle> Device::createBuffer(std::size_t bytes)
{
  if (bytes == 0 || bytes > MAX_SDL_BYTES) {
    return fail(gpu_errors::INVALID_SIZE);
  }
  const auto info = SDL_GPUBufferCreateInfo{
      .usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,
      .size = static_cast<Uint32>(bytes),
      .props = 0,
  };
  auto* const buffer = SDL_CreateGPUBuffer(impl_->device, &info);
  if (buffer == nullptr) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  auto inserted =
      impl_->buffers.insert(BufferRecord{.buffer = buffer, .bytes = bytes});
  if (!inserted) {
    SDL_ReleaseGPUBuffer(impl_->device, buffer);
    return tl::unexpected<Error>{inserted.error()};
  }
  return BufferHandle{.slot = *inserted};
}

Result<TextureHandle> Device::createRenderTarget(std::uint32_t width,
                                                 std::uint32_t height)
{
  if (width == 0 || height == 0 ||
      static_cast<std::size_t>(height) >
          MAX_SDL_BYTES / BYTES_PER_PIXEL / width) {
    return fail(gpu_errors::INVALID_SIZE);
  }
  const auto info = SDL_GPUTextureCreateInfo{
      .type = SDL_GPU_TEXTURETYPE_2D,
      .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
      .usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
      .width = width,
      .height = height,
      .layer_count_or_depth = 1,
      .num_levels = 1,
      .sample_count = SDL_GPU_SAMPLECOUNT_1,
      .props = 0,
  };
  auto* const texture = SDL_CreateGPUTexture(impl_->device, &info);
  if (texture == nullptr) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  auto inserted = impl_->textures.insert(
      TextureRecord{.texture = texture, .width = width, .height = height});
  if (!inserted) {
    SDL_ReleaseGPUTexture(impl_->device, texture);
    return tl::unexpected<Error>{inserted.error()};
  }
  return TextureHandle{.slot = *inserted};
}

Result<PipelineHandle> Device::createPipeline(PipelineKind kind)
{
  const auto blobs = selectShaderBlobs(ShaderBlobRequest{
      .format = impl_->shaderFormat,
      .files = nacar::gpu::shaders::gpuShaders(),
      .pipeline = kind,
  });
  if (!blobs) {
    return tl::unexpected<Error>{blobs.error()};
  }

  auto vertexInfo = SDL_GPUShaderCreateInfo{};
  vertexInfo.code_size = blobs->vertex.size();
  vertexInfo.code = blobs->vertex.data();
  vertexInfo.entrypoint = VERTEX_ENTRY;
  vertexInfo.format = blobs->format;
  vertexInfo.stage = SDL_GPU_SHADERSTAGE_VERTEX;
  vertexInfo.num_storage_buffers = 1;
  vertexInfo.num_uniform_buffers = 1;
  auto* const vertex = SDL_CreateGPUShader(impl_->device, &vertexInfo);
  if (vertex == nullptr) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }

  auto fragmentInfo = SDL_GPUShaderCreateInfo{};
  fragmentInfo.code_size = blobs->fragment.size();
  fragmentInfo.code = blobs->fragment.data();
  fragmentInfo.entrypoint = FRAGMENT_ENTRY;
  fragmentInfo.format = blobs->format;
  fragmentInfo.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
  fragmentInfo.num_storage_buffers = kind == PipelineKind::rect ? 2U : 1U;
  auto* const fragment = SDL_CreateGPUShader(impl_->device, &fragmentInfo);
  if (fragment == nullptr) {
    SDL_ReleaseGPUShader(impl_->device, vertex);
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }

  auto color = SDL_GPUColorTargetDescription{};
  color.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  color.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  color.blend_state.dst_color_blendfactor =
      SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
  color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  color.blend_state.dst_alpha_blendfactor =
      SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
  color.blend_state.color_write_mask =
      SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G |
      SDL_GPU_COLORCOMPONENT_B | SDL_GPU_COLORCOMPONENT_A;
  color.blend_state.enable_blend = true;
  color.blend_state.enable_color_write_mask = true;

  auto pipelineInfo = SDL_GPUGraphicsPipelineCreateInfo{};
  pipelineInfo.vertex_shader = vertex;
  pipelineInfo.fragment_shader = fragment;
  pipelineInfo.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  pipelineInfo.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
  pipelineInfo.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
  pipelineInfo.rasterizer_state.front_face =
      SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
  pipelineInfo.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
  pipelineInfo.target_info.color_target_descriptions = &color;
  pipelineInfo.target_info.num_color_targets = 1;
  auto* const pipeline =
      SDL_CreateGPUGraphicsPipeline(impl_->device, &pipelineInfo);
  SDL_ReleaseGPUShader(impl_->device, vertex);
  SDL_ReleaseGPUShader(impl_->device, fragment);
  if (pipeline == nullptr) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  auto inserted = impl_->pipelines.insert(
      PipelineRecord{.pipeline = pipeline, .kind = kind});
  if (!inserted) {
    SDL_ReleaseGPUGraphicsPipeline(impl_->device, pipeline);
    return tl::unexpected<Error>{inserted.error()};
  }
  return PipelineHandle{.slot = *inserted};
}

Result<void> Device::release(BufferHandle handle)
{
  const auto* const record = impl_->buffers.find(handle.slot);
  if (record == nullptr) {
    return fail(gpu_errors::STALE_HANDLE);
  }
  SDL_ReleaseGPUBuffer(impl_->device, record->buffer);
  impl_->buffers.erase(handle.slot);
  return {};
}

Result<void> Device::release(TextureHandle handle)
{
  const auto* const record = impl_->textures.find(handle.slot);
  if (record == nullptr) {
    return fail(gpu_errors::STALE_HANDLE);
  }
  SDL_ReleaseGPUTexture(impl_->device, record->texture);
  if (record->download != nullptr) {
    SDL_ReleaseGPUTransferBuffer(impl_->device, record->download);
  }
  impl_->textures.erase(handle.slot);
  return {};
}

Result<void> Device::release(PipelineHandle handle)
{
  const auto* const record = impl_->pipelines.find(handle.slot);
  if (record == nullptr) {
    return fail(gpu_errors::STALE_HANDLE);
  }
  SDL_ReleaseGPUGraphicsPipeline(impl_->device, record->pipeline);
  impl_->pipelines.erase(handle.slot);
  return {};
}

Result<void> Device::beginFrame()
{
  if (impl_->commands != nullptr) {
    return fail(gpu_errors::FRAME_STATE, "a frame is already open");
  }
  auto& frame = impl_->currentFrame();
  auto waited = impl_->waitForSlot(frame);
  if (!waited) {
    return tl::unexpected<Error>{waited.error()};
  }
  impl_->commands = SDL_AcquireGPUCommandBuffer(impl_->device);
  if (impl_->commands == nullptr) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  frame.uploadUsed = 0;
  return {};
}

Result<void> Device::uploadRects(BufferHandle buffer,
                                 std::span<const RectInstance> instances)
{
  return upload(buffer, std::as_bytes(instances));
}

Result<void> Device::upload(BufferHandle buffer,
                            std::span<const std::byte> bytes)
{
  if (impl_->commands == nullptr) {
    return fail(gpu_errors::FRAME_STATE, "upload needs an open frame");
  }
  const auto* const record = impl_->buffers.find(buffer.slot);
  if (record == nullptr) {
    return fail(gpu_errors::STALE_HANDLE);
  }
  const auto byteCount = bytes.size();
  if (byteCount > record->bytes) {
    return fail(gpu_errors::BUFFER_TOO_SMALL,
                "the instances do not fit the buffer");
  }
  if (byteCount == 0) {
    return {};
  }
  auto& frame = impl_->currentFrame();
  const auto offset = frame.uploadUsed;
  if (offset + byteCount > impl_->uploadCapacity) {
    return fail(gpu_errors::UPLOAD_OVERFLOW);
  }
  auto* const mapped =
      SDL_MapGPUTransferBuffer(impl_->device, frame.upload, false);
  if (mapped == nullptr) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  std::memcpy(static_cast<std::byte*>(mapped) + offset, bytes.data(),
              byteCount);
  SDL_UnmapGPUTransferBuffer(impl_->device, frame.upload);
  const auto source = SDL_GPUTransferBufferLocation{
      .transfer_buffer = frame.upload,
      .offset = static_cast<Uint32>(offset),
  };
  const auto destination = SDL_GPUBufferRegion{
      .buffer = record->buffer,
      .offset = 0,
      .size = static_cast<Uint32>(byteCount),
  };
  auto* const copy = SDL_BeginGPUCopyPass(impl_->commands);
  SDL_UploadToGPUBuffer(copy, &source, &destination, true);
  SDL_EndGPUCopyPass(copy);
  frame.uploadUsed = alignUp(offset + byteCount, UPLOAD_ALIGNMENT);
  ++impl_->statistics.uploads;
  return {};
}

Result<void> Device::drawRects(const RectPassParameters& pass)
{
  const auto batch = std::array<DrawBatch, 1>{DrawBatch{
      .pipeline = pass.pipeline,
      .instances = pass.instances,
      .first = 0,
      .count = pass.count,
  }};
  return drawPass(DrawPassParameters{
      .target = pass.target,
      .stops = BufferHandle{},
      .clear = pass.clear,
      .clearColor = pass.clearColor,
      .batches = batch,
  });
}

Result<void> Device::drawPass(const DrawPassParameters& pass)
{
  if (impl_->commands == nullptr) {
    return fail(gpu_errors::FRAME_STATE, "drawPass needs an open frame");
  }
  const auto* const target = impl_->textures.find(pass.target.slot);
  if (target == nullptr) {
    return fail(gpu_errors::STALE_HANDLE);
  }
  const auto stopsHandle =
      pass.stops == BufferHandle{} ? impl_->placeholderStops : pass.stops;
  const auto* const stops = impl_->buffers.find(stopsHandle.slot);
  if (stops == nullptr) {
    return fail(gpu_errors::STALE_HANDLE);
  }
  for (const auto& batch : pass.batches) {
    const auto* const pipeline = impl_->pipelines.find(batch.pipeline.slot);
    const auto* const instances = impl_->buffers.find(batch.instances.slot);
    if (pipeline == nullptr || instances == nullptr) {
      return fail(gpu_errors::STALE_HANDLE);
    }
    const auto end = static_cast<std::size_t>(batch.first) + batch.count;
    if (end * instanceBytes(pipeline->kind) > instances->bytes) {
      return fail(gpu_errors::BUFFER_TOO_SMALL,
                  "the draw reads more instances than the buffer holds");
    }
  }
  auto colorTarget = SDL_GPUColorTargetInfo{};
  colorTarget.texture = target->texture;
  colorTarget.clear_color = SDL_FColor{
      .r = pass.clearColor.red,
      .g = pass.clearColor.green,
      .b = pass.clearColor.blue,
      .a = pass.clearColor.alpha,
  };
  colorTarget.load_op = pass.clear ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
  colorTarget.store_op = SDL_GPU_STOREOP_STORE;
  auto* const render =
      SDL_BeginGPURenderPass(impl_->commands, &colorTarget, 1, nullptr);
  ++impl_->statistics.passes;
  for (const auto& batch : pass.batches) {
    const auto* const pipeline = impl_->pipelines.find(batch.pipeline.slot);
    const auto* const instances = impl_->buffers.find(batch.instances.slot);
    const auto view = ShaderView{
        .viewport = {static_cast<float>(target->width),
                     static_cast<float>(target->height), 0.0F, 0.0F},
        .batch = {batch.first, 0U, 0U, 0U},
    };
    SDL_PushGPUVertexUniformData(impl_->commands, 0, &view, sizeof(view));
    SDL_BindGPUGraphicsPipeline(render, pipeline->pipeline);
    SDL_BindGPUVertexStorageBuffers(render, 0, &instances->buffer, 1);
    if (pipeline->kind == PipelineKind::rect) {
      const auto fragmentBuffers =
          std::array<SDL_GPUBuffer*, 2>{instances->buffer, stops->buffer};
      SDL_BindGPUFragmentStorageBuffers(render, 0, fragmentBuffers.data(), 2);
    }
    else {
      SDL_BindGPUFragmentStorageBuffers(render, 0, &instances->buffer, 1);
    }
    if (batch.count > 0) {
      SDL_DrawGPUPrimitives(render, VERTICES_PER_RECT, batch.count, 0, 0);
      ++impl_->statistics.draws;
    }
  }
  SDL_EndGPURenderPass(render);
  return {};
}

DeviceStatistics Device::statistics() const
{
  return impl_->statistics;
}

Result<void> Device::endFrame()
{
  if (impl_->commands == nullptr) {
    return fail(gpu_errors::FRAME_STATE, "endFrame needs an open frame");
  }
  auto* const commands = impl_->commands;
  impl_->commands = nullptr;
  auto& frame = impl_->currentFrame();
  frame.fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
  ++impl_->frameIndex;
  if (frame.fence == nullptr) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  return {};
}

Result<void> Device::readback(TextureHandle texture,
                              std::span<std::uint8_t> pixels)
{
  if (impl_->commands != nullptr) {
    return fail(gpu_errors::FRAME_STATE, "readback needs the open frame ended");
  }
  auto* const record = impl_->textures.find(texture.slot);
  if (record == nullptr) {
    return fail(gpu_errors::STALE_HANDLE);
  }
  const auto bytes = static_cast<std::size_t>(record->width) * record->height *
                     BYTES_PER_PIXEL;
  if (pixels.size() < bytes) {
    return fail(gpu_errors::BUFFER_TOO_SMALL,
                "the pixel span is smaller than the target");
  }
  if (record->download == nullptr) {
    const auto info = SDL_GPUTransferBufferCreateInfo{
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
        .size = static_cast<Uint32>(bytes),
        .props = 0,
    };
    record->download = SDL_CreateGPUTransferBuffer(impl_->device, &info);
    if (record->download == nullptr) {
      return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
    }
  }
  if (!SDL_WaitForGPUIdle(impl_->device)) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  auto* const commands = SDL_AcquireGPUCommandBuffer(impl_->device);
  if (commands == nullptr) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  auto* const copy = SDL_BeginGPUCopyPass(commands);
  const auto source = SDL_GPUTextureRegion{
      .texture = record->texture,
      .mip_level = 0,
      .layer = 0,
      .x = 0,
      .y = 0,
      .z = 0,
      .w = record->width,
      .h = record->height,
      .d = 1,
  };
  const auto destination = SDL_GPUTextureTransferInfo{
      .transfer_buffer = record->download,
      .offset = 0,
      .pixels_per_row = record->width,
      .rows_per_layer = record->height,
  };
  SDL_DownloadFromGPUTexture(copy, &source, &destination);
  SDL_EndGPUCopyPass(copy);
  auto* const fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
  if (fence == nullptr) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  const auto waited = SDL_WaitForGPUFences(impl_->device, true, &fence, 1);
  SDL_ReleaseGPUFence(impl_->device, fence);
  if (!waited) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  const auto* const mapped =
      SDL_MapGPUTransferBuffer(impl_->device, record->download, false);
  if (mapped == nullptr) {
    return fail(gpu_errors::BACKEND_FAILURE, SDL_GetError());
  }
  std::memcpy(pixels.data(), mapped, bytes);
  SDL_UnmapGPUTransferBuffer(impl_->device, record->download);
  return {};
}
}
