#include "allocation-counter.hxx"
#include "gpu-test-support.hxx"
#include "gpu/device.hxx"
#include "gpu/rect-instance.hxx"

#include <SDL3/SDL_stdinc.h>
#include <atomic>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

namespace
{
namespace gpu = nacar::gpu;
namespace gpu_test = nacar::gpu_test;
namespace test = nacar::test;

constexpr std::uint32_t WIDTH = 1280;
constexpr std::uint32_t HEIGHT = 720;
constexpr std::uint32_t INSTANCES = 1000;
constexpr std::size_t WARM_UP_FRAMES = 3;
constexpr std::size_t MEASURED_FRAMES = 100;

std::atomic<std::size_t>& sdlAllocations()
{
  static std::atomic<std::size_t> count{0};
  return count;
}

void* countedSdlMalloc(std::size_t size)
{
  nacar::test::recordSdlSite();
  sdlAllocations().fetch_add(1, std::memory_order_relaxed);
  return std::malloc(size);
}

void* countedSdlCalloc(std::size_t count, std::size_t size)
{
  nacar::test::recordSdlSite();
  sdlAllocations().fetch_add(1, std::memory_order_relaxed);
  return std::calloc(count, size);
}

void* countedSdlRealloc(void* memory, std::size_t size)
{
  nacar::test::recordSdlSite();
  sdlAllocations().fetch_add(1, std::memory_order_relaxed);
  return std::realloc(memory, size);
}

void countedSdlFree(void* memory)
{
  std::free(memory);
}

gpu::RectInstance rectAt(std::uint32_t index)
{
  const auto columnIndex = index % 40U;
  const auto rowIndex = index / 40U;
  const auto column = static_cast<float>(columnIndex) * 30.0F;
  const auto row = static_cast<float>(rowIndex) * 20.0F;
  return gpu::RectInstance{
      .box = gpu::Float4{.x = column, .y = row, .z = 28.0F, .w = 18.0F},
      .radii = gpu::Float4{.x = 4.0F, .y = 4.0F, .z = 4.0F, .w = 4.0F},
      .fill = gpu::Float4{.x = 0.2F, .y = 0.6F, .z = 0.9F, .w = 0.8F},
      .border = gpu::Float4{.x = 1.0F, .y = 1.0F, .z = 1.0F, .w = 1.0F},
      .clip = gpu::Float4{.x = 0.0F, .y = 0.0F, .z = 1280.0F, .w = 720.0F},
      .clipRadii = gpu::Float4{},
      .params = gpu::Float4{.x = 1.0F, .y = 0.0F, .z = 0.0F, .w = 0.0F},
      .gradient = gpu::Float4{},
      .gradientRange = gpu::Uint4{},
  };
}

bool frame(gpu::Device& device, gpu::TextureHandle target,
           gpu::PipelineHandle pipeline, gpu::BufferHandle buffer,
           const std::vector<gpu::RectInstance>& instances,
           std::vector<std::uint8_t>& pixels)
{
  const auto began = device.beginFrame().has_value();
  const auto uploaded = device.uploadRects(buffer, instances).has_value();
  const auto drawn = device
                         .drawRects(gpu::RectPassParameters{
                             .target = target,
                             .pipeline = pipeline,
                             .instances = buffer,
                             .count = INSTANCES,
                             .clear = true,
                             .clearColor = {},
                         })
                         .has_value();
  const auto ended = device.endFrame().has_value();
  const auto read = device.readback(target, pixels).has_value();
  return began && uploaded && drawn && ended && read;
}
}

TEST_CASE("the allocation counter sees a heap allocation in this binary",
          "[gpu][alloc]")
{
  const auto before = test::allocationCount();

  const auto block = std::make_unique<std::uint64_t>(1U);
  const std::uint64_t* volatile sink = block.get();

  CHECK(test::allocationCount() - before >= 1U);
  CHECK(sink == block.get());
}

TEST_CASE("steady-state GPU frames allocate nothing from the C++ or SDL heap")
{
  REQUIRE(SDL_SetMemoryFunctions(countedSdlMalloc, countedSdlCalloc,
                                 countedSdlRealloc, countedSdlFree));
  auto device =
      gpu_test::requireDevice(gpu::DeviceParameters{.validation = false});
  auto target = device.createRenderTarget(WIDTH, HEIGHT);
  REQUIRE(target.has_value());
  auto pipeline = device.createPipeline(gpu::PipelineKind::rect);
  REQUIRE(pipeline.has_value());
  auto buffer = device.createBuffer(INSTANCES * sizeof(gpu::RectInstance));
  REQUIRE(buffer.has_value());

  auto instances = std::vector<gpu::RectInstance>{};
  instances.reserve(INSTANCES);
  for (auto index = std::uint32_t{0}; index < INSTANCES; ++index) {
    instances.push_back(rectAt(index));
  }
  auto pixels =
      std::vector<std::uint8_t>(static_cast<std::size_t>(WIDTH) * HEIGHT * 4U);

  auto ok = true;
  for (auto warm = std::size_t{0}; warm < WARM_UP_FRAMES; ++warm) {
    ok = frame(device, *target, *pipeline, *buffer, instances, pixels) && ok;
  }

  const auto cxxBefore = test::allocationCount();
  const auto sdlBefore = sdlAllocations().load();
  test::recordCallSites(true);
  for (auto index = std::size_t{0}; index < MEASURED_FRAMES; ++index) {
    ok = frame(device, *target, *pipeline, *buffer, instances, pixels) && ok;
  }
  const auto cxxAfter = test::allocationCount();
  const auto sdlAfter = sdlAllocations().load();
  test::recordCallSites(false);
  test::printCallSites();
  REQUIRE(ok);
  INFO("operator new calls across " << MEASURED_FRAMES
                                    << " frames: " << (cxxAfter - cxxBefore));
  INFO("SDL allocations across " << MEASURED_FRAMES
                                 << " frames: " << (sdlAfter - sdlBefore));
  CHECK(cxxAfter == cxxBefore);
  CHECK(sdlAfter == sdlBefore);
}
