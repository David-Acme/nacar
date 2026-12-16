#pragma once

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_stdinc.h>
#include <cstdint>

namespace nacar::test
{
enum class SdlCall : std::uint8_t
{
  initSubsystem,
  createProperties,
  createTransferBuffer,
  createBuffer,
  createTexture,
  createShader,
  createPipeline,
  waitForFences,
  acquireCommands,
  mapTransferBuffer,
  submitCommands,
  waitForIdle,
  count
};

void armSdlFault(SdlCall call, std::uint32_t passes = 0);
void disarmSdlFaults();

bool wrapSdlInitSubSystem(SDL_InitFlags flags) asm("__wrap_SDL_InitSubSystem");
SDL_PropertiesID wrapSdlCreateProperties() asm("__wrap_SDL_CreateProperties");
SDL_GPUTransferBuffer* wrapSdlCreateGPUTransferBuffer(
    SDL_GPUDevice* device,
    const SDL_GPUTransferBufferCreateInfo*
        createinfo) asm("__wrap_SDL_CreateGPUTransferBuffer");
SDL_GPUBuffer*
wrapSdlCreateGPUBuffer(SDL_GPUDevice* device,
                       const SDL_GPUBufferCreateInfo*
                           createinfo) asm("__wrap_SDL_CreateGPUBuffer");
SDL_GPUTexture*
wrapSdlCreateGPUTexture(SDL_GPUDevice* device,
                        const SDL_GPUTextureCreateInfo*
                            createinfo) asm("__wrap_SDL_CreateGPUTexture");
SDL_GPUShader*
wrapSdlCreateGPUShader(SDL_GPUDevice* device,
                       const SDL_GPUShaderCreateInfo*
                           createinfo) asm("__wrap_SDL_CreateGPUShader");
SDL_GPUGraphicsPipeline* wrapSdlCreateGPUGraphicsPipeline(
    SDL_GPUDevice* device,
    const SDL_GPUGraphicsPipelineCreateInfo*
        createinfo) asm("__wrap_SDL_CreateGPUGraphicsPipeline");
bool wrapSdlWaitForGPUFences(SDL_GPUDevice* device, bool waitAll,
                             SDL_GPUFence* const* fences,
                             Uint32 count) asm("__wrap_SDL_WaitForGPUFences");
SDL_GPUCommandBuffer* wrapSdlAcquireGPUCommandBuffer(SDL_GPUDevice* device) asm(
    "__wrap_SDL_AcquireGPUCommandBuffer");
void* wrapSdlMapGPUTransferBuffer(
    SDL_GPUDevice* device, SDL_GPUTransferBuffer* transferBuffer,
    bool cycle) asm("__wrap_SDL_MapGPUTransferBuffer");
SDL_GPUFence* wrapSdlSubmitGPUCommandBufferAndAcquireFence(
    SDL_GPUCommandBuffer*
        commands) asm("__wrap_SDL_SubmitGPUCommandBufferAndAcquireFence");
bool wrapSdlWaitForGPUIdle(SDL_GPUDevice* device) asm(
    "__wrap_SDL_WaitForGPUIdle");
}
