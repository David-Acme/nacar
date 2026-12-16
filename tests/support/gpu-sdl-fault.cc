#include "gpu-sdl-fault.hxx"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_properties.h>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace nacar::test
{
namespace
{
constexpr std::size_t CALL_COUNT = static_cast<std::size_t>(SdlCall::count);

std::array<std::atomic<std::uint32_t>, CALL_COUNT> faults{};

bool takeFault(SdlCall call)
{
  auto& state = faults[static_cast<std::size_t>(call)];
  auto remaining = state.load();
  while (remaining > 0 &&
         !state.compare_exchange_weak(remaining, remaining - 1)) {
  }
  return remaining == 1;
}
}

void armSdlFault(SdlCall call, std::uint32_t passes)
{
  faults[static_cast<std::size_t>(call)].store(passes + 1);
}

void disarmSdlFaults()
{
  for (auto& state : faults) {
    state.store(0);
  }
}

extern "C" {
bool __real_SDL_InitSubSystem(SDL_InitFlags flags);
bool __wrap_SDL_InitSubSystem(SDL_InitFlags flags);
SDL_PropertiesID __real_SDL_CreateProperties(void);
SDL_PropertiesID __wrap_SDL_CreateProperties(void);
SDL_GPUTransferBuffer* __real_SDL_CreateGPUTransferBuffer(
    SDL_GPUDevice* device, const SDL_GPUTransferBufferCreateInfo* createinfo);
SDL_GPUTransferBuffer* __wrap_SDL_CreateGPUTransferBuffer(
    SDL_GPUDevice* device, const SDL_GPUTransferBufferCreateInfo* createinfo);
SDL_GPUBuffer*
__real_SDL_CreateGPUBuffer(SDL_GPUDevice* device,
                           const SDL_GPUBufferCreateInfo* createinfo);
SDL_GPUBuffer*
__wrap_SDL_CreateGPUBuffer(SDL_GPUDevice* device,
                           const SDL_GPUBufferCreateInfo* createinfo);
SDL_GPUTexture*
__real_SDL_CreateGPUTexture(SDL_GPUDevice* device,
                            const SDL_GPUTextureCreateInfo* createinfo);
SDL_GPUTexture*
__wrap_SDL_CreateGPUTexture(SDL_GPUDevice* device,
                            const SDL_GPUTextureCreateInfo* createinfo);
SDL_GPUShader*
__real_SDL_CreateGPUShader(SDL_GPUDevice* device,
                           const SDL_GPUShaderCreateInfo* createinfo);
SDL_GPUShader*
__wrap_SDL_CreateGPUShader(SDL_GPUDevice* device,
                           const SDL_GPUShaderCreateInfo* createinfo);
SDL_GPUGraphicsPipeline* __real_SDL_CreateGPUGraphicsPipeline(
    SDL_GPUDevice* device, const SDL_GPUGraphicsPipelineCreateInfo* createinfo);
SDL_GPUGraphicsPipeline* __wrap_SDL_CreateGPUGraphicsPipeline(
    SDL_GPUDevice* device, const SDL_GPUGraphicsPipelineCreateInfo* createinfo);
bool __real_SDL_WaitForGPUFences(SDL_GPUDevice* device, bool waitAll,
                                 SDL_GPUFence* const* fences, Uint32 count);
bool __wrap_SDL_WaitForGPUFences(SDL_GPUDevice* device, bool waitAll,
                                 SDL_GPUFence* const* fences, Uint32 count);
SDL_GPUCommandBuffer* __real_SDL_AcquireGPUCommandBuffer(SDL_GPUDevice* device);
SDL_GPUCommandBuffer* __wrap_SDL_AcquireGPUCommandBuffer(SDL_GPUDevice* device);
void* __real_SDL_MapGPUTransferBuffer(SDL_GPUDevice* device,
                                      SDL_GPUTransferBuffer* transferBuffer,
                                      bool cycle);
void* __wrap_SDL_MapGPUTransferBuffer(SDL_GPUDevice* device,
                                      SDL_GPUTransferBuffer* transferBuffer,
                                      bool cycle);
SDL_GPUFence* __real_SDL_SubmitGPUCommandBufferAndAcquireFence(
    SDL_GPUCommandBuffer* commands);
SDL_GPUFence* __wrap_SDL_SubmitGPUCommandBufferAndAcquireFence(
    SDL_GPUCommandBuffer* commands);
bool __real_SDL_WaitForGPUIdle(SDL_GPUDevice* device);
bool __wrap_SDL_WaitForGPUIdle(SDL_GPUDevice* device);

bool __wrap_SDL_InitSubSystem(SDL_InitFlags flags)
{
  if (takeFault(SdlCall::initSubsystem)) {
    return false;
  }
  return __real_SDL_InitSubSystem(flags);
}

SDL_PropertiesID __wrap_SDL_CreateProperties(void)
{
  if (takeFault(SdlCall::createProperties)) {
    return 0;
  }
  return __real_SDL_CreateProperties();
}

SDL_GPUTransferBuffer* __wrap_SDL_CreateGPUTransferBuffer(
    SDL_GPUDevice* device, const SDL_GPUTransferBufferCreateInfo* createinfo)
{
  if (takeFault(SdlCall::createTransferBuffer)) {
    return nullptr;
  }
  return __real_SDL_CreateGPUTransferBuffer(device, createinfo);
}

SDL_GPUBuffer*
__wrap_SDL_CreateGPUBuffer(SDL_GPUDevice* device,
                           const SDL_GPUBufferCreateInfo* createinfo)
{
  if (takeFault(SdlCall::createBuffer)) {
    return nullptr;
  }
  return __real_SDL_CreateGPUBuffer(device, createinfo);
}

SDL_GPUTexture*
__wrap_SDL_CreateGPUTexture(SDL_GPUDevice* device,
                            const SDL_GPUTextureCreateInfo* createinfo)
{
  if (takeFault(SdlCall::createTexture)) {
    return nullptr;
  }
  return __real_SDL_CreateGPUTexture(device, createinfo);
}

SDL_GPUShader*
__wrap_SDL_CreateGPUShader(SDL_GPUDevice* device,
                           const SDL_GPUShaderCreateInfo* createinfo)
{
  if (takeFault(SdlCall::createShader)) {
    return nullptr;
  }
  return __real_SDL_CreateGPUShader(device, createinfo);
}

SDL_GPUGraphicsPipeline* __wrap_SDL_CreateGPUGraphicsPipeline(
    SDL_GPUDevice* device, const SDL_GPUGraphicsPipelineCreateInfo* createinfo)
{
  if (takeFault(SdlCall::createPipeline)) {
    return nullptr;
  }
  return __real_SDL_CreateGPUGraphicsPipeline(device, createinfo);
}

bool __wrap_SDL_WaitForGPUFences(SDL_GPUDevice* device, bool waitAll,
                                 SDL_GPUFence* const* fences, Uint32 count)
{
  if (takeFault(SdlCall::waitForFences)) {
    return false;
  }
  return __real_SDL_WaitForGPUFences(device, waitAll, fences, count);
}

SDL_GPUCommandBuffer* __wrap_SDL_AcquireGPUCommandBuffer(SDL_GPUDevice* device)
{
  if (takeFault(SdlCall::acquireCommands)) {
    return nullptr;
  }
  return __real_SDL_AcquireGPUCommandBuffer(device);
}

void* __wrap_SDL_MapGPUTransferBuffer(SDL_GPUDevice* device,
                                      SDL_GPUTransferBuffer* transferBuffer,
                                      bool cycle)
{
  if (takeFault(SdlCall::mapTransferBuffer)) {
    return nullptr;
  }
  return __real_SDL_MapGPUTransferBuffer(device, transferBuffer, cycle);
}

SDL_GPUFence*
__wrap_SDL_SubmitGPUCommandBufferAndAcquireFence(SDL_GPUCommandBuffer* commands)
{
  if (takeFault(SdlCall::submitCommands)) {
    SDL_CancelGPUCommandBuffer(commands);
    return nullptr;
  }
  return __real_SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
}

bool __wrap_SDL_WaitForGPUIdle(SDL_GPUDevice* device)
{
  if (takeFault(SdlCall::waitForIdle)) {
    return false;
  }
  return __real_SDL_WaitForGPUIdle(device);
}
}
}
