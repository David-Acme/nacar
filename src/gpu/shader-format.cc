#include "gpu/shader-format.hxx"

#include "embedded-file.hxx"
#include "gpu/gpu-errors.hxx"

#include <SDL3/SDL_gpu.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string_view>

namespace nacar::gpu
{
namespace
{
constexpr std::size_t SPIRV_WORD_BYTES = sizeof(std::uint32_t);

struct ShaderFiles
{
  SDL_GPUShaderFormat format;
  std::string_view vertex;
  std::string_view fragment;
};

constexpr std::array<ShaderFiles, 3> SHADER_FILES{{
    {.format = SDL_GPU_SHADERFORMAT_DXIL,
     .vertex = "rect.vertex.dxil",
     .fragment = "rect.fragment.dxil"},
    {.format = SDL_GPU_SHADERFORMAT_METALLIB,
     .vertex = "rect.vertex.metallib",
     .fragment = "rect.fragment.metallib"},
    {.format = SDL_GPU_SHADERFORMAT_SPIRV,
     .vertex = "rect.spv",
     .fragment = "rect.spv"},
}};

const nacar::embed::EmbeddedFile*
findFile(std::span<const nacar::embed::EmbeddedFile> files,
         std::string_view name)
{
  for (const auto& file : files) {
    if (file.name == name) {
      return &file;
    }
  }
  return nullptr;
}
}

SDL_GPUShaderFormat
embeddedShaderFormats(std::span<const nacar::embed::EmbeddedFile> files)
{
  SDL_GPUShaderFormat formats = SDL_GPU_SHADERFORMAT_INVALID;
  for (const auto& set : SHADER_FILES) {
    if (findFile(files, set.vertex) != nullptr &&
        findFile(files, set.fragment) != nullptr) {
      formats |= set.format;
    }
  }
  return formats;
}

Result<SDL_GPUShaderFormat> chooseShaderFormat(SDL_GPUShaderFormat embedded,
                                               SDL_GPUShaderFormat supported)
{
  for (const auto& set : SHADER_FILES) {
    if ((embedded & supported & set.format) != 0) {
      return set.format;
    }
  }
  return fail(gpu_errors::SHADER_FORMAT_MISMATCH);
}

Result<ShaderBlobs>
selectShaderBlobs(SDL_GPUShaderFormat format,
                  std::span<const nacar::embed::EmbeddedFile> files)
{
  for (const auto& set : SHADER_FILES) {
    if (set.format != format) {
      continue;
    }
    const auto* const vertex = findFile(files, set.vertex);
    const auto* const fragment = findFile(files, set.fragment);
    if (vertex == nullptr || fragment == nullptr) {
      return fail(gpu_errors::SHADER_UNAVAILABLE,
                  "a stage blob is not embedded");
    }
    if (format == SDL_GPU_SHADERFORMAT_SPIRV &&
        vertex->bytes.size() % SPIRV_WORD_BYTES != 0) {
      return fail(gpu_errors::SHADER_UNAVAILABLE,
                  "the SPIR-V blob is not whole words");
    }
    return ShaderBlobs{.format = format,
                       .vertex = vertex->bytes,
                       .fragment = fragment->bytes};
  }
  return fail(gpu_errors::SHADER_UNAVAILABLE, "the shader format is unknown");
}
}
