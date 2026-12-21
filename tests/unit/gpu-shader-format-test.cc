#include "embedded-file.hxx"
#include "gpu-test-support.hxx"
#include "gpu/device.hxx"
#include "gpu/gpu-errors.hxx"
#include "gpu/shader-format.hxx"

#include <SDL3/SDL_gpu.h>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace
{
namespace gpu = nacar::gpu;
namespace gpu_errors = nacar::gpu_errors;
namespace gpu_test = nacar::gpu_test;
using gpu_test::failedWith;
using nacar::embed::EmbeddedFile;

constexpr std::array<std::uint8_t, 8> VERTEX_DXIL{1, 2, 3, 4, 5, 6, 7, 8};
constexpr std::array<std::uint8_t, 8> FRAGMENT_DXIL{8, 7, 6, 5, 4, 3, 2, 1};
constexpr std::array<std::uint8_t, 8> SPIRV_WORDS{3, 2, 1, 0, 0, 0, 0, 0};
constexpr std::array<std::uint8_t, 4> METAL_VERTEX{9, 9, 9, 9};
constexpr std::array<std::uint8_t, 5> SPIRV_NOT_WORDS{1, 2, 3, 4, 5};
constexpr std::array<std::uint8_t, 8> SHADOW_VERTEX_DXIL{11, 12, 13, 14,
                                                         15, 16, 17, 18};
constexpr std::array<std::uint8_t, 8> SHADOW_FRAGMENT_DXIL{18, 17, 16, 15,
                                                           14, 13, 12, 11};

EmbeddedFile fileOf(std::string_view name, std::span<const std::uint8_t> bytes)
{
  return EmbeddedFile{.name = name, .bytes = bytes};
}

std::vector<EmbeddedFile> dxilTable()
{
  return {fileOf("rect.vertex.dxil", VERTEX_DXIL),
          fileOf("rect.fragment.dxil", FRAGMENT_DXIL),
          fileOf("shadow.vertex.dxil", SHADOW_VERTEX_DXIL),
          fileOf("shadow.fragment.dxil", SHADOW_FRAGMENT_DXIL),
          fileOf("rect.spv", SPIRV_WORDS),
          fileOf("shadow.spv", SPIRV_WORDS)};
}

std::vector<EmbeddedFile> spirvTable()
{
  return {fileOf("rect.spv", SPIRV_WORDS), fileOf("shadow.spv", SPIRV_WORDS)};
}
}

TEST_CASE("a table with both DXIL stages embeds DXIL and the SPIR-V fallback")
{
  const auto files = dxilTable();
  const auto formats = gpu::embeddedShaderFormats(files);
  CHECK(formats == (SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_SPIRV));
}

TEST_CASE("a DXIL device takes the DXIL vertex and fragment blobs")
{
  const auto files = dxilTable();
  const auto blobs = gpu::selectShaderBlobs(
      gpu::ShaderBlobRequest{.format = SDL_GPU_SHADERFORMAT_DXIL,
                             .files = files});
  REQUIRE(blobs.has_value());
  CHECK(blobs->format == SDL_GPU_SHADERFORMAT_DXIL);
  CHECK(blobs->vertex.data() == VERTEX_DXIL.data());
  CHECK(blobs->vertex.size() == VERTEX_DXIL.size());
  CHECK(blobs->fragment.data() == FRAGMENT_DXIL.data());
  CHECK(blobs->fragment.size() == FRAGMENT_DXIL.size());
}

TEST_CASE("a shadow pipeline takes the shadow blobs, not the rect blobs")
{
  const auto files = dxilTable();
  const auto blobs = gpu::selectShaderBlobs(gpu::ShaderBlobRequest{
      .format = SDL_GPU_SHADERFORMAT_DXIL,
      .files = files,
      .pipeline = gpu::PipelineKind::shadow,
  });
  REQUIRE(blobs.has_value());
  CHECK(blobs->vertex.data() == SHADOW_VERTEX_DXIL.data());
  CHECK(blobs->fragment.data() == SHADOW_FRAGMENT_DXIL.data());
}

TEST_CASE("a format is embedded only when every pipeline has both stages")
{
  const auto files =
      std::vector<EmbeddedFile>{fileOf("rect.vertex.dxil", VERTEX_DXIL),
                                fileOf("rect.fragment.dxil", FRAGMENT_DXIL),
                                fileOf("rect.spv", SPIRV_WORDS)};
  CHECK(gpu::embeddedShaderFormats(files) == SDL_GPU_SHADERFORMAT_INVALID);
}

TEST_CASE("a SPIR-V device takes the one SPIR-V blob for both stages")
{
  const auto files = dxilTable();
  const auto blobs = gpu::selectShaderBlobs(
      gpu::ShaderBlobRequest{.format = SDL_GPU_SHADERFORMAT_SPIRV,
                             .files = files});
  REQUIRE(blobs.has_value());
  CHECK(blobs->format == SDL_GPU_SHADERFORMAT_SPIRV);
  CHECK(blobs->vertex.data() == SPIRV_WORDS.data());
  CHECK(blobs->fragment.data() == SPIRV_WORDS.data());
}

TEST_CASE("a Metal table embeds metallib stages and no SPIR-V")
{
  const auto files =
      std::vector<EmbeddedFile>{fileOf("rect.vertex.metallib", METAL_VERTEX),
                                fileOf("rect.fragment.metallib", METAL_VERTEX),
                                fileOf("shadow.vertex.metallib", METAL_VERTEX),
                                fileOf("shadow.fragment.metallib",
                                       METAL_VERTEX)};
  CHECK(gpu::embeddedShaderFormats(files) == SDL_GPU_SHADERFORMAT_METALLIB);
  const auto blobs = gpu::selectShaderBlobs(
      gpu::ShaderBlobRequest{.format = SDL_GPU_SHADERFORMAT_METALLIB,
                             .files = files});
  REQUIRE(blobs.has_value());
  CHECK(blobs->vertex.data() == METAL_VERTEX.data());
}

TEST_CASE("a format counts as embedded only when both stage blobs are present")
{
  const auto files =
      std::vector<EmbeddedFile>{fileOf("rect.vertex.dxil", VERTEX_DXIL)};
  CHECK(gpu::embeddedShaderFormats(files) == SDL_GPU_SHADERFORMAT_INVALID);
  CHECK(
      failedWith(gpu::selectShaderBlobs(
                     gpu::ShaderBlobRequest{.format = SDL_GPU_SHADERFORMAT_DXIL,
                                            .files = files}),
                 gpu_errors::SHADER_UNAVAILABLE));
}

TEST_CASE("a device that accepts none of the embedded formats is a "
          "shader-format mismatch")
{
  const auto files = spirvTable();
  const auto embedded = gpu::embeddedShaderFormats(files);
  CHECK(failedWith(gpu::chooseShaderFormat(embedded, SDL_GPU_SHADERFORMAT_DXIL),
                   gpu_errors::SHADER_FORMAT_MISMATCH));
}

TEST_CASE("a device that accepts an embedded format chooses it, preferring "
          "DXIL when it takes both")
{
  const auto files = dxilTable();
  const auto embedded = gpu::embeddedShaderFormats(files);
  const auto onlySpirv =
      gpu::chooseShaderFormat(embedded, SDL_GPU_SHADERFORMAT_SPIRV);
  REQUIRE(onlySpirv.has_value());
  CHECK(*onlySpirv == SDL_GPU_SHADERFORMAT_SPIRV);
  const auto both =
      gpu::chooseShaderFormat(embedded, SDL_GPU_SHADERFORMAT_DXIL |
                                            SDL_GPU_SHADERFORMAT_SPIRV);
  REQUIRE(both.has_value());
  CHECK(*both == SDL_GPU_SHADERFORMAT_DXIL);
}

TEST_CASE("a SPIR-V blob that is not whole 32-bit words is malformed")
{
  const auto files =
      std::vector<EmbeddedFile>{fileOf("rect.spv", SPIRV_NOT_WORDS)};
  CHECK(failedWith(gpu::selectShaderBlobs(
                       gpu::ShaderBlobRequest{.format =
                                                  SDL_GPU_SHADERFORMAT_SPIRV,
                                              .files = files}),
                   gpu_errors::SHADER_UNAVAILABLE));
}

TEST_CASE("a format with no table entry selects no blobs")
{
  const auto files = dxilTable();
  CHECK(
      failedWith(gpu::selectShaderBlobs(
                     gpu::ShaderBlobRequest{.format = SDL_GPU_SHADERFORMAT_MSL,
                                            .files = files}),
                 gpu_errors::SHADER_UNAVAILABLE));
}
