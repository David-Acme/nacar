#include "gpu/shader-format.hxx"
#include "gpuShaders.hxx"

#include <SDL3/SDL_gpu.h>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Windows embeds the SPIR-V and DXIL shaders")
{
  CHECK(nacar::gpu::embeddedShaderFormats(nacar::gpu::shaders::gpuShaders()) ==
        (SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_SPIRV));
}
