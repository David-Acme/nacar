#include "gpu-sdl-fault.hxx"
#include "gpu-test-support.hxx"
#include "gpu/device.hxx"
#include "gpu/gpu-errors.hxx"
#include "gpu/rect-instance.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace
{
namespace gpu = nacar::gpu;
namespace gpu_errors = nacar::gpu_errors;
namespace gpu_test = nacar::gpu_test;
using gpu_test::failedWith;
using nacar::test::armSdlFault;
using nacar::test::disarmSdlFaults;
using nacar::test::SdlCall;

constexpr std::uint32_t TARGET_SIDE = 4;
constexpr std::size_t BYTES_PER_PIXEL = 4;
constexpr std::size_t TARGET_BYTES =
    static_cast<std::size_t>(TARGET_SIDE) * TARGET_SIDE * BYTES_PER_PIXEL;

struct DisarmOnExit
{
  DisarmOnExit() = default;
  DisarmOnExit(const DisarmOnExit&) = delete;
  DisarmOnExit(DisarmOnExit&&) = delete;
  DisarmOnExit& operator=(const DisarmOnExit&) = delete;
  DisarmOnExit& operator=(DisarmOnExit&&) = delete;
  ~DisarmOnExit() { disarmSdlFaults(); }
};

gpu::DeviceParameters quietParameters()
{
  return gpu::DeviceParameters{.validation = false};
}
}

TEST_CASE("a failed SDL video start reports gpu.device-unavailable")
{
  const DisarmOnExit disarm{};
  armSdlFault(SdlCall::initSubsystem);
  const auto device = gpu::Device::create(quietParameters());
  CHECK(failedWith(device, gpu_errors::DEVICE_UNAVAILABLE));
}

TEST_CASE("a failed SDL properties allocation reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  armSdlFault(SdlCall::createProperties);
  const auto device = gpu::Device::create(quietParameters());
  CHECK(failedWith(device, gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed frame upload buffer reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  armSdlFault(SdlCall::createTransferBuffer);
  const auto device = gpu::Device::create(quietParameters());
  CHECK(failedWith(device, gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed buffer creation reports gpu.backend-failure and the device "
          "keeps working")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  armSdlFault(SdlCall::createBuffer);
  CHECK(failedWith(device.createBuffer(64), gpu_errors::BACKEND_FAILURE));
  CHECK(device.createBuffer(64).has_value());
}

TEST_CASE("a failed render target creation reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  armSdlFault(SdlCall::createTexture);
  CHECK(failedWith(device.createRenderTarget(TARGET_SIDE, TARGET_SIDE),
                   gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed vertex shader reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  armSdlFault(SdlCall::createShader);
  CHECK(failedWith(device.createPipeline(gpu::PipelineKind::rect),
                   gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed fragment shader reports gpu.backend-failure and the next "
          "pipeline builds")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  armSdlFault(SdlCall::createShader, 1);
  CHECK(failedWith(device.createPipeline(gpu::PipelineKind::rect),
                   gpu_errors::BACKEND_FAILURE));
  CHECK(device.createPipeline(gpu::PipelineKind::rect).has_value());
}

TEST_CASE("a failed graphics pipeline reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  armSdlFault(SdlCall::createPipeline);
  CHECK(failedWith(device.createPipeline(gpu::PipelineKind::rect),
                   gpu_errors::BACKEND_FAILURE));
}

TEST_CASE(
    "a failed fence wait at the start of a frame reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  REQUIRE(device.beginFrame().has_value());
  REQUIRE(device.endFrame().has_value());
  REQUIRE(device.beginFrame().has_value());
  REQUIRE(device.endFrame().has_value());
  armSdlFault(SdlCall::waitForFences);
  CHECK(failedWith(device.beginFrame(), gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed command buffer acquire at the start of a frame reports "
          "gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  armSdlFault(SdlCall::acquireCommands);
  CHECK(failedWith(device.beginFrame(), gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed transfer map in uploadRects reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  auto buffer = device.createBuffer(sizeof(gpu::RectInstance));
  REQUIRE(buffer.has_value());
  REQUIRE(device.beginFrame().has_value());
  armSdlFault(SdlCall::mapTransferBuffer);
  auto instance = gpu::RectInstance{};
  CHECK(failedWith(device.uploadRects(*buffer, std::span{&instance, 1}),
                   gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed submit in endFrame reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  REQUIRE(device.beginFrame().has_value());
  armSdlFault(SdlCall::submitCommands);
  CHECK(failedWith(device.endFrame(), gpu_errors::BACKEND_FAILURE));
}

TEST_CASE(
    "a failed download buffer creation in readback reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(TARGET_SIDE, TARGET_SIDE);
  REQUIRE(target.has_value());
  auto pixels = std::vector<std::uint8_t>(TARGET_BYTES);
  armSdlFault(SdlCall::createTransferBuffer);
  CHECK(failedWith(device.readback(*target, pixels),
                   gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed idle wait in readback reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(TARGET_SIDE, TARGET_SIDE);
  REQUIRE(target.has_value());
  auto pixels = std::vector<std::uint8_t>(TARGET_BYTES);
  armSdlFault(SdlCall::waitForIdle);
  CHECK(failedWith(device.readback(*target, pixels),
                   gpu_errors::BACKEND_FAILURE));
}

TEST_CASE(
    "a failed command buffer acquire in readback reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(TARGET_SIDE, TARGET_SIDE);
  REQUIRE(target.has_value());
  auto pixels = std::vector<std::uint8_t>(TARGET_BYTES);
  armSdlFault(SdlCall::acquireCommands);
  CHECK(failedWith(device.readback(*target, pixels),
                   gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed submit in readback reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(TARGET_SIDE, TARGET_SIDE);
  REQUIRE(target.has_value());
  auto pixels = std::vector<std::uint8_t>(TARGET_BYTES);
  armSdlFault(SdlCall::submitCommands);
  CHECK(failedWith(device.readback(*target, pixels),
                   gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed fence wait in readback reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(TARGET_SIDE, TARGET_SIDE);
  REQUIRE(target.has_value());
  auto pixels = std::vector<std::uint8_t>(TARGET_BYTES);
  armSdlFault(SdlCall::waitForFences);
  CHECK(failedWith(device.readback(*target, pixels),
                   gpu_errors::BACKEND_FAILURE));
}

TEST_CASE("a failed download map in readback reports gpu.backend-failure")
{
  const DisarmOnExit disarm{};
  auto device = gpu_test::requireDevice();
  auto target = device.createRenderTarget(TARGET_SIDE, TARGET_SIDE);
  REQUIRE(target.has_value());
  auto pixels = std::vector<std::uint8_t>(TARGET_BYTES);
  armSdlFault(SdlCall::mapTransferBuffer);
  CHECK(failedWith(device.readback(*target, pixels),
                   gpu_errors::BACKEND_FAILURE));
}
