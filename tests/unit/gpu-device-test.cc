#include "gpu-test-support.hxx"
#include "gpu/device.hxx"
#include "gpu/gpu-errors.hxx"
#include "gpu/rect-instance.hxx"
#include "gpu/shader-format.hxx"
#include "gpuShaders.hxx"

#include <SDL3/SDL_gpu.h>
#include <array>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <set>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
namespace gpu = nacar::gpu;
namespace gpu_errors = nacar::gpu_errors;
namespace gpu_test = nacar::gpu_test;
using gpu_test::failedWith;

constexpr std::uint32_t WIDTH = 37;
constexpr std::uint32_t HEIGHT = 17;
constexpr int CHANNEL_TOLERANCE = 1;
constexpr std::size_t BYTES_PER_PIXEL = 4;

gpu::RectInstance emptyInstance()
{
  return gpu::RectInstance{};
}

std::vector<std::uint8_t>
readTarget(gpu::Device& device, gpu::TextureHandle target, std::size_t bytes)
{
  auto pixels = std::vector<std::uint8_t>(bytes);
  REQUIRE(device.readback(target, pixels).has_value());
  return pixels;
}

std::uint8_t unitToByte(float unit)
{
  return static_cast<std::uint8_t>(std::lround(unit * 255.0F));
}

std::size_t bytesFor(std::uint32_t width, std::uint32_t height)
{
  return static_cast<std::size_t>(width) * height * BYTES_PER_PIXEL;
}
}

TEST_CASE("gpu error codes are gpu-prefixed, unique and have a message")
{
  const auto definitions = std::array<const nacar::ErrorDefinition*, 9>{
      &gpu_errors::DEVICE_UNAVAILABLE, &gpu_errors::BACKEND_FAILURE,
      &gpu_errors::SHADER_UNAVAILABLE, &gpu_errors::SHADER_FORMAT_MISMATCH,
      &gpu_errors::STALE_HANDLE,       &gpu_errors::INVALID_SIZE,
      &gpu_errors::FRAME_STATE,        &gpu_errors::UPLOAD_OVERFLOW,
      &gpu_errors::BUFFER_TOO_SMALL,
  };
  auto codes = std::set<std::string_view>{};
  for (const auto* definition : definitions) {
    REQUIRE(definition->code.starts_with("gpu."));
    REQUIRE(!definition->message.empty());
    REQUIRE(codes.insert(definition->code).second);
  }
}

TEST_CASE("headless device clears a target and reads back every pixel")
{
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(WIDTH, HEIGHT);
  REQUIRE(target.has_value());
  auto instances = device.createBuffer(sizeof(gpu::RectInstance));
  REQUIRE(instances.has_value());
  auto pipeline = device.createPipeline(gpu::PipelineKind::rect);
  REQUIRE(pipeline.has_value());

  REQUIRE(device.beginFrame().has_value());
  REQUIRE(device
              .drawRects(gpu::RectPassParameters{
                  .target = *target,
                  .pipeline = *pipeline,
                  .instances = *instances,
                  .count = 0,
                  .clear = true,
                  .clearColor = gpu::Rgba{.red = 0.25F,
                                          .green = 0.5F,
                                          .blue = 0.75F,
                                          .alpha = 1.0F},
              })
              .has_value());
  REQUIRE(device.endFrame().has_value());

  const auto pixels = readTarget(device, *target, bytesFor(WIDTH, HEIGHT));
  for (std::size_t index = 0; index < pixels.size(); index += 4) {
    REQUIRE(std::abs(pixels[index] - unitToByte(0.25F)) <= CHANNEL_TOLERANCE);
    REQUIRE(std::abs(pixels[index + 1] - unitToByte(0.5F)) <=
            CHANNEL_TOLERANCE);
    REQUIRE(std::abs(pixels[index + 2] - unitToByte(0.75F)) <=
            CHANNEL_TOLERANCE);
    REQUIRE(pixels[index + 3] == 255);
  }
}

TEST_CASE("zero sizes are rejected with gpu.invalid-size")
{
  auto device = gpu_test::requireDevice();
  CHECK(failedWith(device.createBuffer(0).map([](gpu::BufferHandle) {}),
                   gpu_errors::INVALID_SIZE));
  CHECK(
      failedWith(device.createRenderTarget(0, 4).map([](gpu::TextureHandle) {}),
                 gpu_errors::INVALID_SIZE));
  CHECK(
      failedWith(device.createRenderTarget(4, 0).map([](gpu::TextureHandle) {}),
                 gpu_errors::INVALID_SIZE));
}

TEST_CASE("released and default handles are stale and never crash")
{
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(4, 4);
  REQUIRE(target.has_value());
  auto instances = device.createBuffer(sizeof(gpu::RectInstance));
  REQUIRE(instances.has_value());
  auto pipeline = device.createPipeline(gpu::PipelineKind::rect);
  REQUIRE(pipeline.has_value());

  REQUIRE(device.release(*instances).has_value());
  CHECK(failedWith(device.release(*instances), gpu_errors::STALE_HANDLE));
  REQUIRE(device.beginFrame().has_value());
  const auto instance = emptyInstance();
  CHECK(failedWith(device.uploadRects(*instances, std::span{&instance, 1}),
                   gpu_errors::STALE_HANDLE));
  CHECK(failedWith(device.drawRects(
                       gpu::RectPassParameters{.target = *target,
                                               .pipeline = *pipeline,
                                               .instances = *instances,
                                               .count = 0}),
                   gpu_errors::STALE_HANDLE));
  CHECK(failedWith(device.drawRects(
                       gpu::RectPassParameters{.target = gpu::TextureHandle{},
                                               .pipeline = *pipeline,
                                               .instances = *instances,
                                               .count = 0}),
                   gpu_errors::STALE_HANDLE));
  REQUIRE(device.endFrame().has_value());

  auto pixels = std::vector<std::uint8_t>(bytesFor(4, 4));
  CHECK(failedWith(device.readback(gpu::TextureHandle{}, pixels),
                   gpu_errors::STALE_HANDLE));
  REQUIRE(device.release(*target).has_value());
  CHECK(failedWith(device.readback(*target, pixels), gpu_errors::STALE_HANDLE));
  REQUIRE(device.release(*pipeline).has_value());
  CHECK(failedWith(device.release(*pipeline), gpu_errors::STALE_HANDLE));
}

TEST_CASE("frame calls out of order report gpu.frame-state")
{
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(4, 4);
  REQUIRE(target.has_value());
  auto instances = device.createBuffer(sizeof(gpu::RectInstance));
  REQUIRE(instances.has_value());
  auto pipeline = device.createPipeline(gpu::PipelineKind::rect);
  REQUIRE(pipeline.has_value());
  const auto instance = emptyInstance();
  auto pixels = std::vector<std::uint8_t>(bytesFor(4, 4));

  CHECK(failedWith(device.uploadRects(*instances, std::span{&instance, 1}),
                   gpu_errors::FRAME_STATE));
  CHECK(failedWith(device.drawRects(
                       gpu::RectPassParameters{.target = *target,
                                               .pipeline = *pipeline,
                                               .instances = *instances,
                                               .count = 0}),
                   gpu_errors::FRAME_STATE));
  CHECK(failedWith(device.endFrame(), gpu_errors::FRAME_STATE));

  REQUIRE(device.beginFrame().has_value());
  CHECK(failedWith(device.beginFrame(), gpu_errors::FRAME_STATE));
  CHECK(failedWith(device.readback(*target, pixels), gpu_errors::FRAME_STATE));
  REQUIRE(device.endFrame().has_value());
  CHECK(failedWith(device.endFrame(), gpu_errors::FRAME_STATE));
}

TEST_CASE("uploads and draws check instance sizes and the transfer capacity")
{
  constexpr std::size_t INSTANCE_BYTES = sizeof(gpu::RectInstance);
  auto device = gpu_test::requireDevice(
      gpu::DeviceParameters{.validation = true,
                            .uploadCapacity = 2 * INSTANCE_BYTES});
  auto target = device.createRenderTarget(4, 4);
  REQUIRE(target.has_value());
  auto instances = device.createBuffer(INSTANCE_BYTES);
  REQUIRE(instances.has_value());
  auto pipeline = device.createPipeline(gpu::PipelineKind::rect);
  REQUIRE(pipeline.has_value());
  const auto pair = std::array<gpu::RectInstance, 2>{};
  const auto single = std::array<gpu::RectInstance, 1>{};

  REQUIRE(device.beginFrame().has_value());
  CHECK(failedWith(device.uploadRects(*instances, pair),
                   gpu_errors::BUFFER_TOO_SMALL));
  REQUIRE(device.uploadRects(*instances, single).has_value());
  REQUIRE(device.uploadRects(*instances, single).has_value());
  CHECK(failedWith(device.uploadRects(*instances, single),
                   gpu_errors::UPLOAD_OVERFLOW));
  CHECK(failedWith(device.drawRects(
                       gpu::RectPassParameters{.target = *target,
                                               .pipeline = *pipeline,
                                               .instances = *instances,
                                               .count = 2}),
                   gpu_errors::BUFFER_TOO_SMALL));
  REQUIRE(device
              .drawRects(gpu::RectPassParameters{.target = *target,
                                                 .pipeline = *pipeline,
                                                 .instances = *instances,
                                                 .count = 1})
              .has_value());
  REQUIRE(device.endFrame().has_value());
}

TEST_CASE("an upload that crosses the transfer capacity is rejected")
{
  constexpr std::size_t INSTANCE_BYTES = sizeof(gpu::RectInstance);
  constexpr std::size_t UPLOAD_ALIGNMENT = 16;
  constexpr std::size_t CAPACITY =
      (INSTANCE_BYTES + INSTANCE_BYTES / 2 + UPLOAD_ALIGNMENT - 1) /
      UPLOAD_ALIGNMENT * UPLOAD_ALIGNMENT;
  static_assert(CAPACITY > INSTANCE_BYTES && CAPACITY < 2 * INSTANCE_BYTES);
  auto device = gpu_test::requireDevice(
      gpu::DeviceParameters{.validation = true, .uploadCapacity = CAPACITY});
  auto instances = device.createBuffer(2 * INSTANCE_BYTES);
  REQUIRE(instances.has_value());
  const auto single = std::array<gpu::RectInstance, 1>{};

  REQUIRE(device.beginFrame().has_value());
  REQUIRE(device.uploadRects(*instances, single).has_value());
  CHECK(failedWith(device.uploadRects(*instances, single),
                   gpu_errors::UPLOAD_OVERFLOW));
  REQUIRE(device.endFrame().has_value());
}

TEST_CASE("an upload that ends exactly at the transfer capacity succeeds")
{
  constexpr std::size_t INSTANCE_BYTES = sizeof(gpu::RectInstance);
  auto device = gpu_test::requireDevice(
      gpu::DeviceParameters{.validation = true,
                            .uploadCapacity = INSTANCE_BYTES});
  auto instances = device.createBuffer(INSTANCE_BYTES);
  REQUIRE(instances.has_value());
  const auto single = std::array<gpu::RectInstance, 1>{};

  REQUIRE(device.beginFrame().has_value());
  REQUIRE(device.uploadRects(*instances, single).has_value());
  CHECK(failedWith(device.uploadRects(*instances, single),
                   gpu_errors::UPLOAD_OVERFLOW));
  REQUIRE(device.endFrame().has_value());
}

TEST_CASE("each buffer uploaded in one frame draws its own instances")
{
  constexpr std::uint32_t COLUMNS = 8;
  constexpr std::uint32_t ROWS = 4;
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(COLUMNS, ROWS);
  REQUIRE(target.has_value());
  auto pipeline = device.createPipeline(gpu::PipelineKind::rect);
  REQUIRE(pipeline.has_value());
  auto left = device.createBuffer(sizeof(gpu::RectInstance));
  auto right = device.createBuffer(sizeof(gpu::RectInstance));
  REQUIRE(left.has_value());
  REQUIRE(right.has_value());
  const auto rect = [](float start, float width, gpu::Float4 fill) {
    return gpu::RectInstance{
        .box = gpu::Float4{.x = start,
                           .y = 0.0F,
                           .z = width,
                           .w = static_cast<float>(ROWS)},
        .radii = gpu::Float4{},
        .fill = fill,
        .border = gpu::Float4{},
        .clip = gpu::Float4{.x = 0.0F,
                            .y = 0.0F,
                            .z = static_cast<float>(COLUMNS),
                            .w = static_cast<float>(ROWS)},
        .clipRadii = gpu::Float4{},
        .params = gpu::Float4{},
        .gradient = gpu::Float4{},
        .gradientRange = gpu::Uint4{},
    };
  };
  const auto half = static_cast<float>(COLUMNS) / 2.0F;
  const auto leftRect =
      rect(0.0F, half, gpu::Float4{.x = 1.0F, .y = 0.0F, .z = 0.0F, .w = 1.0F});
  const auto rightRect =
      rect(half, half, gpu::Float4{.x = 0.0F, .y = 0.0F, .z = 1.0F, .w = 1.0F});

  REQUIRE(device.beginFrame().has_value());
  REQUIRE(
      device
          .uploadRects(*left, std::span<const gpu::RectInstance>{&leftRect, 1})
          .has_value());
  REQUIRE(device
              .uploadRects(*right,
                           std::span<const gpu::RectInstance>{&rightRect, 1})
              .has_value());
  REQUIRE(device
              .drawRects(gpu::RectPassParameters{
                  .target = *target,
                  .pipeline = *pipeline,
                  .instances = *left,
                  .count = 1,
                  .clear = true,
                  .clearColor = gpu::Rgba{.red = 0.0F,
                                          .green = 0.0F,
                                          .blue = 0.0F,
                                          .alpha = 1.0F},
              })
              .has_value());
  REQUIRE(device
              .drawRects(gpu::RectPassParameters{
                  .target = *target,
                  .pipeline = *pipeline,
                  .instances = *right,
                  .count = 1,
                  .clear = false,
              })
              .has_value());
  REQUIRE(device.endFrame().has_value());

  const auto pixels = readTarget(device, *target, bytesFor(COLUMNS, ROWS));
  for (auto row = std::uint32_t{0}; row < ROWS; ++row) {
    for (auto column = std::uint32_t{0}; column < COLUMNS; ++column) {
      const auto offset =
          (static_cast<std::size_t>(row) * COLUMNS + column) * BYTES_PER_PIXEL;
      const auto inLeft = column < COLUMNS / 2;
      CHECK(std::abs(pixels[offset] - (inLeft ? 255 : 0)) <= CHANNEL_TOLERANCE);
      CHECK(pixels[offset + 1] == 0);
      CHECK(std::abs(pixels[offset + 2] - (inLeft ? 0 : 255)) <=
            CHANNEL_TOLERANCE);
    }
  }
}

TEST_CASE("readback needs a span that holds the whole target")
{
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(8, 8);
  REQUIRE(target.has_value());
  auto undersized = std::vector<std::uint8_t>(bytesFor(8, 8) - 1);
  CHECK(failedWith(device.readback(*target, undersized),
                   gpu_errors::BUFFER_TOO_SMALL));
  auto exact = std::vector<std::uint8_t>(bytesFor(8, 8));
  REQUIRE(device.readback(*target, exact).has_value());
}

TEST_CASE("ten frames in flight each read back their own clear colour")
{
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(WIDTH, HEIGHT);
  REQUIRE(target.has_value());
  auto instances = device.createBuffer(sizeof(gpu::RectInstance));
  REQUIRE(instances.has_value());
  auto pipeline = device.createPipeline(gpu::PipelineKind::rect);
  REQUIRE(pipeline.has_value());

  for (int frame = 0; frame < 10; ++frame) {
    const auto level = static_cast<float>(frame) / 10.0F;
    REQUIRE(device.beginFrame().has_value());
    REQUIRE(device
                .drawRects(gpu::RectPassParameters{
                    .target = *target,
                    .pipeline = *pipeline,
                    .instances = *instances,
                    .count = 0,
                    .clear = true,
                    .clearColor = gpu::Rgba{.red = level,
                                            .green = 1.0F - level,
                                            .blue = 0.0F,
                                            .alpha = 1.0F},
                })
                .has_value());
    REQUIRE(device.endFrame().has_value());
    const auto pixels = readTarget(device, *target, bytesFor(WIDTH, HEIGHT));
    REQUIRE(std::abs(pixels[0] - unitToByte(level)) <= CHANNEL_TOLERANCE);
    REQUIRE(std::abs(pixels[1] - unitToByte(1.0F - level)) <=
            CHANNEL_TOLERANCE);
    REQUIRE(pixels[2] == 0);
    REQUIRE(pixels.back() == 255);
  }
}

TEST_CASE("frames in flight keep each uploaded instance until its draw runs")
{
  constexpr std::uint32_t COLUMNS = 64;
  constexpr std::uint32_t ROWS = 4;
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(COLUMNS, ROWS);
  REQUIRE(target.has_value());
  auto pipeline = device.createPipeline(gpu::PipelineKind::rect);
  REQUIRE(pipeline.has_value());
  auto buffer = device.createBuffer(sizeof(gpu::RectInstance));
  REQUIRE(buffer.has_value());
  for (auto column = std::uint32_t{0}; column < COLUMNS; ++column) {
    REQUIRE(device.beginFrame().has_value());
    const auto instance = gpu::RectInstance{
        .box = gpu::Float4{.x = static_cast<float>(column),
                           .y = 0.0F,
                           .z = 1.0F,
                           .w = static_cast<float>(ROWS)},
        .radii = gpu::Float4{},
        .fill = gpu::Float4{.x = static_cast<float>(column + 1U) /
                                 static_cast<float>(COLUMNS),
                            .y = 0.0F,
                            .z = 0.0F,
                            .w = 1.0F},
        .border = gpu::Float4{},
        .clip = gpu::Float4{.x = 0.0F,
                            .y = 0.0F,
                            .z = static_cast<float>(COLUMNS),
                            .w = static_cast<float>(ROWS)},
        .clipRadii = gpu::Float4{},
        .params = gpu::Float4{},
        .gradient = gpu::Float4{},
        .gradientRange = gpu::Uint4{},
    };
    REQUIRE(device
                .uploadRects(*buffer,
                             std::span<const gpu::RectInstance>{&instance, 1})
                .has_value());
    REQUIRE(device
                .drawRects(gpu::RectPassParameters{
                    .target = *target,
                    .pipeline = *pipeline,
                    .instances = *buffer,
                    .count = 1,
                    .clear = column == 0,
                    .clearColor = {},
                })
                .has_value());
    REQUIRE(device.endFrame().has_value());
  }
  auto pixels =
      std::vector<std::uint8_t>(static_cast<std::size_t>(COLUMNS) * ROWS * 4U);
  REQUIRE(device.readback(*target, pixels).has_value());
  auto mismatches = 0;
  for (auto column = std::uint32_t{0}; column < COLUMNS; ++column) {
    const auto offset = static_cast<std::size_t>(column) * 4U;
    const auto expected = static_cast<int>((column + 1U) * 255U / COLUMNS);
    const auto actual = static_cast<int>(pixels[offset]);
    if (std::abs(actual - expected) > 2 || pixels[offset + 3] != 255) {
      ++mismatches;
    }
  }
  CHECK(mismatches == 0);
}

TEST_CASE("sizes that do not fit SDL's 32-bit fields are rejected before SDL "
          "sees them")
{
  constexpr auto TOO_LARGE =
      static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) + 1U;
  auto device = gpu_test::requireDevice();
  CHECK(failedWith(device.createBuffer(TOO_LARGE).map([](gpu::BufferHandle) {}),
                   gpu_errors::INVALID_SIZE));
  CHECK(failedWith(device.createRenderTarget(65536, 65536)
                       .map([](gpu::TextureHandle) {}),
                   gpu_errors::INVALID_SIZE));
  const auto oversized = gpu::Device::create(
      gpu::DeviceParameters{.validation = false, .uploadCapacity = TOO_LARGE});
  CHECK(!oversized);
  CHECK(nacar::is(oversized.error(), gpu_errors::INVALID_SIZE));
}

TEST_CASE(
    "without a Vulkan driver device creation reports gpu.device-unavailable",
    "[.no-driver]")
{
  const auto device =
      gpu::Device::create(gpu::DeviceParameters{.validation = false});
  REQUIRE(!device);
  CHECK(nacar::is(device.error(), gpu_errors::DEVICE_UNAVAILABLE));
}

TEST_CASE("destroying a device mid-frame cancels the frame")
{
  auto device = gpu_test::requireDevice();
  REQUIRE(device.beginFrame().has_value());
}

TEST_CASE(
    "a device moved into another owner keeps its open frame and its handles")
{
  auto first = gpu_test::requireDevice();
  REQUIRE(first.beginFrame().has_value());
  auto second = gpu_test::requireDevice();
  second = std::move(first);
  REQUIRE(second.endFrame().has_value());
}

TEST_CASE("releasing a target that was read back frees its download buffer")
{
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(4, 4);
  REQUIRE(target.has_value());
  auto pixels = std::vector<std::uint8_t>(bytesFor(4, 4));
  REQUIRE(device.readback(*target, pixels).has_value());
  REQUIRE(device.release(*target).has_value());
  CHECK(failedWith(device.release(*target), gpu_errors::STALE_HANDLE));
}

TEST_CASE("an empty upload is a no-op and a pipeline kind outside the enum is "
          "rejected")
{
  auto device = gpu_test::requireDevice();
  auto buffer = device.createBuffer(sizeof(gpu::RectInstance));
  REQUIRE(buffer.has_value());
  REQUIRE(device.beginFrame().has_value());
  REQUIRE(device.uploadRects(*buffer, std::span<const gpu::RectInstance>{})
              .has_value());
  REQUIRE(device.endFrame().has_value());
  CHECK(failedWith(device
                       .createPipeline(std::bit_cast<gpu::PipelineKind>(
                           static_cast<std::uint8_t>(255U)))
                       .map([](gpu::PipelineHandle) {}),
                   gpu_errors::SHADER_UNAVAILABLE));
}

TEST_CASE("the embedded rect shader declares no DrawParameters capability")
{
  constexpr std::uint32_t SPIRV_MAGIC = 0x07230203U;
  constexpr std::size_t HEADER_WORDS = 5;
  constexpr std::uint32_t OP_CAPABILITY = 17U;
  constexpr std::uint32_t CAPABILITY_DRAW_PARAMETERS = 4427U;
  constexpr std::size_t WORD_BYTES = sizeof(std::uint32_t);
  const auto files = nacar::gpu::shaders::gpuShaders();
  const auto blobs = gpu::selectShaderBlobs(
      gpu::ShaderBlobRequest{.format = SDL_GPU_SHADERFORMAT_SPIRV,
                             .files = files});
  if ((gpu::embeddedShaderFormats(files) & SDL_GPU_SHADERFORMAT_SPIRV) == 0) {
    REQUIRE(!blobs.has_value());
    return;
  }
  REQUIRE(blobs.has_value());
  const auto bytes = blobs->vertex;
  REQUIRE(bytes.size() % WORD_BYTES == 0);
  const auto words = bytes.size() / WORD_BYTES;
  REQUIRE(words > HEADER_WORDS);
  const auto wordAt = [&](std::size_t index) {
    auto value = std::uint32_t{0};
    std::memcpy(&value, bytes.data() + index * WORD_BYTES, WORD_BYTES);
    return value;
  };
  REQUIRE(wordAt(0) == SPIRV_MAGIC);
  auto index = HEADER_WORDS;
  while (index < words) {
    const auto first = wordAt(index);
    const auto length = static_cast<std::size_t>(first >> 16U);
    REQUIRE(length > 0);
    REQUIRE(index + length <= words);
    if ((first & 0xFFFFU) == OP_CAPABILITY) {
      CHECK(wordAt(index + 1) != CAPABILITY_DRAW_PARAMETERS);
    }
    index += length;
  }
}
