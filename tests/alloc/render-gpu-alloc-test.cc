#include "allocation-counter.hxx"
#include "gpu-test-support.hxx"
#include "gpu/device.hxx"
#include "render/display-list.hxx"
#include "render/gpu/gpu-renderer.hxx"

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
namespace render = nacar::render;
namespace render_gpu = nacar::render_gpu;
namespace test = nacar::test;

constexpr std::uint32_t WIDTH = 1280;
constexpr std::uint32_t HEIGHT = 720;
constexpr std::uint32_t RECTS = 1000;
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

render::DisplayList sceneOf()
{
  auto list = render::DisplayList{};
  for (auto index = std::uint32_t{0}; index < RECTS; ++index) {
    const auto column = static_cast<float>(index % 40U) * 30.0F;
    const auto rowIndex = index / 40U;
    const auto row = static_cast<float>(rowIndex) * 20.0F;
    list.order.push_back(render::PrimitiveRef{
        .kind = render::PrimitiveKind::rect,
        .index = static_cast<std::uint32_t>(list.rects.size()),
    });
    list.rects.push_back(render::RectRecord{
        .shape =
            render::RoundedRect{
                .box = render::Box{.x = column,
                                   .y = row,
                                   .width = 28,
                                   .height = 18},
                .radii = render::Radii{.topLeft = 4,
                                       .topRight = 4,
                                       .bottomRight = 4,
                                       .bottomLeft = 4},
            },
        .fill = render::Fill{.color = render::Color{.red = 51,
                                                    .green = 153,
                                                    .blue = 230,
                                                    .alpha = 204},
                             .gradient = {}},
        .borderWidth = 1,
        .borderColor =
            render::Color{.red = 255, .green = 255, .blue = 255, .alpha = 255},
        .clip = render::RoundedRect{.box = render::Box{.x = 0,
                                                       .y = 0,
                                                       .width = 1280,
                                                       .height = 720},
                                    .radii = render::Radii{}},
    });
    if (index % 20U == 0U) {
      list.order.push_back(render::PrimitiveRef{
          .kind = render::PrimitiveKind::shadow,
          .index = static_cast<std::uint32_t>(list.shadows.size()),
      });
      list.shadows.push_back(render::ShadowRecord{
          .box = render::Box{.x = column + 2,
                             .y = row + 2,
                             .width = 24,
                             .height = 14},
          .radius = 4,
          .offset = render::Point{.x = 1, .y = 2},
          .blur = 8,
          .spread = 0,
          .color = render::Color{.red = 0, .green = 0, .blue = 0, .alpha = 128},
          .clip = render::RoundedRect{.box = render::Box{.x = 0,
                                                         .y = 0,
                                                         .width = 1280,
                                                         .height = 720},
                                      .radii = render::Radii{}},
      });
    }
  }
  const auto stopFirst = static_cast<std::uint32_t>(list.stops.size());
  for (auto stop = std::uint32_t{0}; stop < 8; ++stop) {
    list.stops.push_back(render::GradientStop{
        .offset = static_cast<float>(stop) / 7.0F,
        .color = render::Color{.red = static_cast<std::uint8_t>(stop * 30),
                               .green = 128,
                               .blue = 200,
                               .alpha = 255},
    });
  }
  auto gradientRect = render::RectRecord{
      .shape = render::RoundedRect{.box = render::Box{.x = 40,
                                                      .y = 600,
                                                      .width = 600,
                                                      .height = 100},
                                   .radii = render::Radii{}},
      .fill = render::Fill{.color = render::Color{.red = 0,
                                                  .green = 0,
                                                  .blue = 0,
                                                  .alpha = 0},
                           .gradient = {}},
      .borderWidth = 0,
      .borderColor = render::Color{.red = 0, .green = 0, .blue = 0, .alpha = 0},
      .clip = render::RoundedRect{.box = render::Box{.x = 0,
                                                     .y = 0,
                                                     .width = 1280,
                                                     .height = 720},
                                  .radii = render::Radii{}},
  };
  gradientRect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::linear,
      .start = render::Point{.x = 40, .y = 600},
      .end = render::Point{.x = 640, .y = 600},
      .radius = 0,
      .startTurn = 0,
      .firstStop = stopFirst,
      .stopCount = 8,
  };
  list.order.push_back(render::PrimitiveRef{
      .kind = render::PrimitiveKind::rect,
      .index = static_cast<std::uint32_t>(list.rects.size()),
  });
  list.rects.push_back(gradientRect);
  return list;
}
}

TEST_CASE("the allocation counter sees a heap allocation in this binary",
          "[render-gpu][alloc]")
{
  const auto before = test::allocationCount();

  const auto block = std::make_unique<std::uint64_t>(1U);
  const std::uint64_t* volatile sink = block.get();

  CHECK(test::allocationCount() - before >= 1U);
  CHECK(sink == block.get());
}

TEST_CASE(
    "steady-state render-gpu frames allocate nothing from the C++ or SDL heap")
{
  REQUIRE(SDL_SetMemoryFunctions(countedSdlMalloc, countedSdlCalloc,
                                 countedSdlRealloc, countedSdlFree));
  auto device =
      gpu_test::requireDevice(gpu::DeviceParameters{.validation = false});
  auto renderer = render_gpu::Renderer::create(device);
  REQUIRE(renderer.has_value());
  auto target = device.createRenderTarget(WIDTH, HEIGHT);
  REQUIRE(target.has_value());
  const auto list = sceneOf();

  auto ok = true;
  for (auto warm = std::size_t{0}; warm < WARM_UP_FRAMES; ++warm) {
    ok = renderer->paint(list, *target).has_value() && ok;
  }

  const auto cxxBefore = test::allocationCount();
  const auto sdlBefore = sdlAllocations().load();
  test::recordCallSites(true);
  for (auto index = std::size_t{0}; index < MEASURED_FRAMES; ++index) {
    ok = renderer->paint(list, *target).has_value() && ok;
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
