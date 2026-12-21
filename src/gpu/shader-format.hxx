#pragma once

#include "embedded-file.hxx"
#include "gpu/device.hxx"

#include <SDL3/SDL_gpu.h>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::gpu
{
struct ShaderBlobs
{
  SDL_GPUShaderFormat format = SDL_GPU_SHADERFORMAT_INVALID;
  std::span<const std::uint8_t> vertex;
  std::span<const std::uint8_t> fragment;
};

struct ShaderBlobRequest
{
  SDL_GPUShaderFormat format = SDL_GPU_SHADERFORMAT_INVALID;
  std::span<const nacar::embed::EmbeddedFile> files;
  PipelineKind pipeline = PipelineKind::rect;
};

SDL_GPUShaderFormat
embeddedShaderFormats(std::span<const nacar::embed::EmbeddedFile> files);

Result<SDL_GPUShaderFormat> chooseShaderFormat(SDL_GPUShaderFormat embedded,
                                               SDL_GPUShaderFormat supported);

Result<ShaderBlobs> selectShaderBlobs(const ShaderBlobRequest& request);
}
