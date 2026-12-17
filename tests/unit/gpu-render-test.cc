#include "gpu-test-support.hxx"
#include "gpu/device.hxx"
#include "gpu/rect-instance.hxx"
#include "render-canvas.hxx"
#include "render/display-list.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace
{
namespace gpu = nacar::gpu;
namespace gpu_test = nacar::gpu_test;
namespace render = nacar::render;
namespace support = nacar::render_test;

constexpr std::uint32_t WIDTH = 64;
constexpr std::uint32_t HEIGHT = 48;
constexpr int TOLERANCE = 2;

using Pixel = std::vector<int>;

gpu::Float4 float4(float x, float y, float z, float w)
{
  return gpu::Float4{.x = x, .y = y, .z = z, .w = w};
}

gpu::Float4 unitColor(render::Color color)
{
  return float4(static_cast<float>(color.red) / 255.0F,
                static_cast<float>(color.green) / 255.0F,
                static_cast<float>(color.blue) / 255.0F,
                static_cast<float>(color.alpha) / 255.0F);
}

gpu::Float4 boxOf(render::Box box)
{
  return float4(box.x, box.y, box.width, box.height);
}

gpu::Float4 radiiOf(render::Radii radii)
{
  return float4(radii.topLeft, radii.topRight, radii.bottomRight,
                radii.bottomLeft);
}

gpu::RectInstance instanceOf(const render::RectRecord& rect)
{
  REQUIRE(!rect.fill.gradient.has_value());
  return gpu::RectInstance{
      .box = boxOf(rect.shape.box),
      .radii = radiiOf(rect.shape.radii),
      .fill = unitColor(rect.fill.color),
      .border = unitColor(rect.borderColor),
      .clip = boxOf(rect.clip.box),
      .clipRadii = radiiOf(rect.clip.radii),
      .params = float4(rect.borderWidth, 0.0F, 0.0F, 0.0F),
      .gradient = float4(0.0F, 0.0F, 0.0F, 0.0F),
      .gradientRange = gpu::Uint4{},
  };
}

std::vector<std::uint8_t> renderOnGpu(const render::DisplayList& list)
{
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(WIDTH, HEIGHT);
  REQUIRE(target.has_value());
  auto pipeline = device.createPipeline(gpu::PipelineKind::rect);
  REQUIRE(pipeline.has_value());
  auto instances = std::vector<gpu::RectInstance>{};
  for (const auto& rect : list.rects) {
    instances.push_back(instanceOf(rect));
  }
  auto buffer =
      device.createBuffer(instances.size() * sizeof(gpu::RectInstance));
  REQUIRE(buffer.has_value());
  REQUIRE(device.beginFrame().has_value());
  REQUIRE(device.uploadRects(*buffer, instances).has_value());
  REQUIRE(device
              .drawRects(gpu::RectPassParameters{
                  .target = *target,
                  .pipeline = *pipeline,
                  .instances = *buffer,
                  .count = static_cast<std::uint32_t>(instances.size()),
                  .clear = true,
                  .clearColor = {},
              })
              .has_value());
  REQUIRE(device.endFrame().has_value());
  auto pixels =
      std::vector<std::uint8_t>(static_cast<std::size_t>(WIDTH) * HEIGHT * 4U);
  REQUIRE(device.readback(*target, pixels).has_value());
  return pixels;
}

Pixel pixelOf(const std::vector<std::uint8_t>& pixels, std::uint32_t x,
              std::uint32_t y)
{
  const auto offset = (static_cast<std::size_t>(y) * WIDTH + x) * 4U;
  return Pixel{pixels[offset], pixels[offset + 1], pixels[offset + 2],
               pixels[offset + 3]};
}

void requireMatchesReference(const render::DisplayList& list)
{
  auto canvas = support::makeCanvas(WIDTH, HEIGHT);
  std::ranges::fill(canvas.pixels, std::byte{0});
  REQUIRE(support::paintWhole(list, canvas).has_value());
  const auto gpuPixels = renderOnGpu(list);
  REQUIRE(gpuPixels.size() == canvas.pixels.size());
  auto worst = 0;
  for (std::size_t index = 0; index < gpuPixels.size(); ++index) {
    const auto expected = std::to_integer<std::uint8_t>(canvas.pixels[index]);
    worst = std::max(worst, std::abs(int{gpuPixels[index]} - int{expected}));
  }
  INFO("worst channel difference from the CPU reference: " << worst);
  CHECK(worst <= TOLERANCE);
}

void requireNear(const Pixel& actual, const Pixel& expected)
{
  for (std::size_t channel = 0; channel < 4; ++channel) {
    INFO("channel " << channel);
    CHECK(std::abs(actual[channel] - expected[channel]) <= TOLERANCE);
  }
}
}

TEST_CASE("solid rect with fractional edges matches the CPU reference and the "
          "edge coverage")
{
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 4.5F,
                                                        .y = 3.25F,
                                                        .width = 30.5F,
                                                        .height = 20.75F},
                                            support::color(40, 200, 90, 255),
                                            support::everything()));
  requireMatchesReference(list);
  const auto pixels = renderOnGpu(list);
  requireNear(pixelOf(pixels, 10, 8), Pixel{40, 200, 90, 255});
  requireNear(pixelOf(pixels, 0, 0), Pixel{0, 0, 0, 0});
  requireNear(pixelOf(pixels, 4, 10), Pixel{20, 100, 45, 128});
}

TEST_CASE("per-corner radii match the CPU reference and clip the corners")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 2, .y = 2, .width = 40, .height = 30},
                         support::color(30, 120, 220, 255),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 8,
                                   .topRight = 0,
                                   .bottomRight = 12,
                                   .bottomLeft = 4};
  support::addRect(list, rect);
  requireMatchesReference(list);
  const auto pixels = renderOnGpu(list);
  requireNear(pixelOf(pixels, 2, 2), Pixel{0, 0, 0, 0});
  requireNear(pixelOf(pixels, 10, 10), Pixel{30, 120, 220, 255});
  requireNear(pixelOf(pixels, 41, 2), Pixel{30, 120, 220, 255});
}

TEST_CASE("radii larger than the box are scaled like the CPU reference")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 6, .y = 6, .width = 20, .height = 10},
                         support::color(200, 90, 20, 255),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 30,
                                   .topRight = 30,
                                   .bottomRight = 30,
                                   .bottomLeft = 30};
  support::addRect(list, rect);
  requireMatchesReference(list);
}

TEST_CASE("a border ring matches the CPU reference and sits over the fill")
{
  auto list = render::DisplayList{};
  auto rect = support::solidRect(render::Box{.x = 10,
                                             .y = 6,
                                             .width = 30,
                                             .height = 24},
                                 support::color(30, 60, 220, 255),
                                 support::everything());
  rect.shape.radii = render::Radii{.topLeft = 6,
                                   .topRight = 6,
                                   .bottomRight = 6,
                                   .bottomLeft = 6};
  rect.borderWidth = 3;
  rect.borderColor = support::color(255, 255, 255, 200);
  support::addRect(list, rect);
  requireMatchesReference(list);
  const auto pixels = renderOnGpu(list);
  requireNear(pixelOf(pixels, 20, 7), Pixel{207, 213, 247, 255});
  requireNear(pixelOf(pixels, 20, 15), Pixel{30, 60, 220, 255});
}

TEST_CASE("a rounded clip cuts fills and borders like the CPU reference")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 64, .height = 48},
                         support::color(200, 50, 50, 255),
                         render::RoundedRect{.box = render::Box{.x = 12,
                                                                .y = 10,
                                                                .width = 28,
                                                                .height = 20},
                                             .radii =
                                                 render::Radii{.topLeft = 9,
                                                               .topRight = 9,
                                                               .bottomRight = 9,
                                                               .bottomLeft =
                                                                   9}});
  rect.borderWidth = 2;
  rect.borderColor = support::color(0, 0, 0, 255);
  rect.shape.radii = render::Radii{};
  support::addRect(list, rect);
  requireMatchesReference(list);
  const auto pixels = renderOnGpu(list);
  requireNear(pixelOf(pixels, 0, 0), Pixel{0, 0, 0, 0});
  requireNear(pixelOf(pixels, 12, 10), Pixel{0, 0, 0, 0});
  requireNear(pixelOf(pixels, 20, 20), Pixel{200, 50, 50, 255});
}

TEST_CASE("translucent rects over each other composite like the CPU reference")
{
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 5,
                                                        .y = 5,
                                                        .width = 30,
                                                        .height = 30},
                                            support::color(255, 0, 0, 128),
                                            support::everything()));
  support::addRect(list, support::solidRect(render::Box{.x = 20,
                                                        .y = 15,
                                                        .width = 30,
                                                        .height = 25},
                                            support::color(0, 0, 255, 128),
                                            support::everything()));
  requireMatchesReference(list);
  const auto pixels = renderOnGpu(list);
  requireNear(pixelOf(pixels, 25, 20), Pixel{64, 0, 128, 192});
}

TEST_CASE("a corner arc that crosses the centre line matches the CPU reference")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 4, .y = 4, .width = 9, .height = 9},
                         support::color(30, 120, 220, 255),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 9,
                                   .topRight = 0,
                                   .bottomRight = 0,
                                   .bottomLeft = 0};
  support::addRect(list, rect);
  requireMatchesReference(list);
}

TEST_CASE("two corner arcs that cross the centre line form a lens like the CPU "
          "reference")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 4, .y = 4, .width = 9, .height = 9},
                         support::color(30, 120, 220, 255),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 9,
                                   .topRight = 0,
                                   .bottomRight = 9,
                                   .bottomLeft = 0};
  support::addRect(list, rect);
  requireMatchesReference(list);
}
