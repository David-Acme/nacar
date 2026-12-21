#include "gpu/shader-format.hxx"

#include "embedded-file.hxx"
#include "gpu/device.hxx"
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
  PipelineKind pipeline;
  std::string_view vertex;
  std::string_view fragment;
};

constexpr std::array<ShaderFiles, 6> SHADER_FILES{{
    {.format = SDL_GPU_SHADERFORMAT_DXIL,
     .pipeline = PipelineKind::rect,
     .vertex = "rect.vertex.dxil",
     .fragment = "rect.fragment.dxil"},
    {.format = SDL_GPU_SHADERFORMAT_DXIL,
     .pipeline = PipelineKind::shadow,
     .vertex = "shadow.vertex.dxil",
     .fragment = "shadow.fragment.dxil"},
    {.format = SDL_GPU_SHADERFORMAT_METALLIB,
     .pipeline = PipelineKind::rect,
     .vertex = "rect.vertex.metallib",
     .fragment = "rect.fragment.metallib"},
    {.format = SDL_GPU_SHADERFORMAT_METALLIB,
     .pipeline = PipelineKind::shadow,
     .vertex = "shadow.vertex.metallib",
     .fragment = "shadow.fragment.metallib"},
    {.format = SDL_GPU_SHADERFORMAT_SPIRV,
     .pipeline = PipelineKind::rect,
     .vertex = "rect.spv",
     .fragment = "rect.spv"},
    {.format = SDL_GPU_SHADERFORMAT_SPIRV,
     .pipeline = PipelineKind::shadow,
     .vertex = "shadow.spv",
     .fragment = "shadow.spv"},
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

bool stagesEmbedded(std::span<const nacar::embed::EmbeddedFile> files,
                    const ShaderFiles& set)
{
  return findFile(files, set.vertex) != nullptr &&
         findFile(files, set.fragment) != nullptr;
}
}

SDL_GPUShaderFormat
embeddedShaderFormats(std::span<const nacar::embed::EmbeddedFile> files)
{
  constexpr std::array<SDL_GPUShaderFormat, 3> FORMATS{{
      SDL_GPU_SHADERFORMAT_DXIL,
      SDL_GPU_SHADERFORMAT_METALLIB,
      SDL_GPU_SHADERFORMAT_SPIRV,
  }};
  SDL_GPUShaderFormat formats = SDL_GPU_SHADERFORMAT_INVALID;
  for (const auto format : FORMATS) {
    auto complete = true;
    auto listed = false;
    for (const auto& set : SHADER_FILES) {
      if (set.format != format) {
        continue;
      }
      listed = true;
      complete = complete && stagesEmbedded(files, set);
    }
    if (listed && complete) {
      formats |= format;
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

Result<ShaderBlobs> selectShaderBlobs(const ShaderBlobRequest& request)
{
  for (const auto& set : SHADER_FILES) {
    if (set.format != request.format || set.pipeline != request.pipeline) {
      continue;
    }
    const auto* const vertex = findFile(request.files, set.vertex);
    const auto* const fragment = findFile(request.files, set.fragment);
    if (vertex == nullptr || fragment == nullptr) {
      return fail(gpu_errors::SHADER_UNAVAILABLE,
                  "a stage blob is not embedded");
    }
    if (request.format == SDL_GPU_SHADERFORMAT_SPIRV &&
        vertex->bytes.size() % SPIRV_WORD_BYTES != 0) {
      return fail(gpu_errors::SHADER_UNAVAILABLE,
                  "the SPIR-V blob is not whole words");
    }
    return ShaderBlobs{.format = request.format,
                       .vertex = vertex->bytes,
                       .fragment = fragment->bytes};
  }
  return fail(gpu_errors::SHADER_UNAVAILABLE,
              "no blob is listed for this format and pipeline");
}
}
