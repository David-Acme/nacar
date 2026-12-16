#include "gpu-sdl-fault.hxx"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_stdinc.h>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace nacar::test
{
namespace
{
constexpr std::size_t CALL_COUNT = static_cast<std::size_t>(SdlCall::count);

std::array<std::atomic<std::uint32_t>, CALL_COUNT>& faults()
{
  static std::array<std::atomic<std::uint32_t>, CALL_COUNT> state{};
  return state;
}

bool takeFault(SdlCall call)
{
  auto& state = faults().at(static_cast<std::size_t>(call));
  auto remaining = state.load();
  while (remaining > 0 &&
         !state.compare_exchange_weak(remaining, remaining - 1)) {
  }
  return remaining == 1;
}
}

bool realSdlInitSubSystem(SDL_InitFlags flags) asm("__real_SDL_InitSubSystem");
SDL_PropertiesID realSdlCreateProperties() asm("__real_SDL_CreateProperties");
SDL_GPUTransferBuffer* realSdlCreateGPUTransferBuffer(
    SDL_GPUDevice* device,
    const SDL_GPUTransferBufferCreateInfo*
        createinfo) asm("__real_SDL_CreateGPUTransferBuffer");
SDL_GPUBuffer*
realSdlCreateGPUBuffer(SDL_GPUDevice* device,
                       const SDL_GPUBufferCreateInfo*
                           createinfo) asm("__real_SDL_CreateGPUBuffer");
SDL_GPUTexture*
realSdlCreateGPUTexture(SDL_GPUDevice* device,
                        const SDL_GPUTextureCreateInfo*
                            createinfo) asm("__real_SDL_CreateGPUTexture");
SDL_GPUShader*
realSdlCreateGPUShader(SDL_GPUDevice* device,
                       const SDL_GPUShaderCreateInfo*
                           createinfo) asm("__real_SDL_CreateGPUShader");
SDL_GPUGraphicsPipeline* realSdlCreateGPUGraphicsPipeline(
    SDL_GPUDevice* device,
    const SDL_GPUGraphicsPipelineCreateInfo*
        createinfo) asm("__real_SDL_CreateGPUGraphicsPipeline");
bool realSdlWaitForGPUFences(SDL_GPUDevice* device, bool waitAll,
                             SDL_GPUFence* const* fences,
                             Uint32 count) asm("__real_SDL_WaitForGPUFences");
SDL_GPUCommandBuffer* realSdlAcquireGPUCommandBuffer(SDL_GPUDevice* device) asm(
    "__real_SDL_AcquireGPUCommandBuffer");
void* realSdlMapGPUTransferBuffer(
    SDL_GPUDevice* device, SDL_GPUTransferBuffer* transferBuffer,
    bool cycle) asm("__real_SDL_MapGPUTransferBuffer");
SDL_GPUFence* realSdlSubmitGPUCommandBufferAndAcquireFence(
    SDL_GPUCommandBuffer*
        commands) asm("__real_SDL_SubmitGPUCommandBufferAndAcquireFence");
bool realSdlWaitForGPUIdle(SDL_GPUDevice* device) asm(
    "__real_SDL_WaitForGPUIdle");

bool wrapSdlInitSubSystem(SDL_InitFlags flags)
{
  if (takeFault(SdlCall::initSubsystem)) {
    return false;
  }
  return realSdlInitSubSystem(flags);
}

SDL_PropertiesID wrapSdlCreateProperties()
{
  if (takeFault(SdlCall::createProperties)) {
    return 0;
  }
  return realSdlCreateProperties();
}

SDL_GPUTransferBuffer* wrapSdlCreateGPUTransferBuffer(
    SDL_GPUDevice* device, const SDL_GPUTransferBufferCreateInfo* createinfo)
{
  if (takeFault(SdlCall::createTransferBuffer)) {
    return nullptr;
  }
  return realSdlCreateGPUTransferBuffer(device, createinfo);
}

SDL_GPUBuffer* wrapSdlCreateGPUBuffer(SDL_GPUDevice* device,
                                      const SDL_GPUBufferCreateInfo* createinfo)
{
  if (takeFault(SdlCall::createBuffer)) {
    return nullptr;
  }
  return realSdlCreateGPUBuffer(device, createinfo);
}

SDL_GPUTexture*
wrapSdlCreateGPUTexture(SDL_GPUDevice* device,
                        const SDL_GPUTextureCreateInfo* createinfo)
{
  if (takeFault(SdlCall::createTexture)) {
    return nullptr;
  }
  return realSdlCreateGPUTexture(device, createinfo);
}

SDL_GPUShader* wrapSdlCreateGPUShader(SDL_GPUDevice* device,
                                      const SDL_GPUShaderCreateInfo* createinfo)
{
  if (takeFault(SdlCall::createShader)) {
    return nullptr;
  }
  return realSdlCreateGPUShader(device, createinfo);
}

SDL_GPUGraphicsPipeline* wrapSdlCreateGPUGraphicsPipeline(
    SDL_GPUDevice* device, const SDL_GPUGraphicsPipelineCreateInfo* createinfo)
{
  if (takeFault(SdlCall::createPipeline)) {
    return nullptr;
  }
  return realSdlCreateGPUGraphicsPipeline(device, createinfo);
}

bool wrapSdlWaitForGPUFences(SDL_GPUDevice* device, bool waitAll,
                             SDL_GPUFence* const* fences, Uint32 count)
{
  if (takeFault(SdlCall::waitForFences)) {
    return false;
  }
  return realSdlWaitForGPUFences(device, waitAll, fences, count);
}

SDL_GPUCommandBuffer* wrapSdlAcquireGPUCommandBuffer(SDL_GPUDevice* device)
{
  if (takeFault(SdlCall::acquireCommands)) {
    return nullptr;
  }
  return realSdlAcquireGPUCommandBuffer(device);
}

void* wrapSdlMapGPUTransferBuffer(SDL_GPUDevice* device,
                                  SDL_GPUTransferBuffer* transferBuffer,
                                  bool cycle)
{
  if (takeFault(SdlCall::mapTransferBuffer)) {
    return nullptr;
  }
  return realSdlMapGPUTransferBuffer(device, transferBuffer, cycle);
}

SDL_GPUFence*
wrapSdlSubmitGPUCommandBufferAndAcquireFence(SDL_GPUCommandBuffer* commands)
{
  if (takeFault(SdlCall::submitCommands)) {
    SDL_CancelGPUCommandBuffer(commands);
    return nullptr;
  }
  return realSdlSubmitGPUCommandBufferAndAcquireFence(commands);
}

bool wrapSdlWaitForGPUIdle(SDL_GPUDevice* device)
{
  if (takeFault(SdlCall::waitForIdle)) {
    return false;
  }
  return realSdlWaitForGPUIdle(device);
}

void armSdlFault(SdlCall call, std::uint32_t passes)
{
  faults().at(static_cast<std::size_t>(call)).store(passes + 1);
}

void disarmSdlFaults()
{
  for (auto& state : faults()) {
    state.store(0);
  }
}
}
