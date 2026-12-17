#pragma once

#include "gpu/device.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <utility>

namespace nacar::gpu_test
{
template <typename Value>
inline bool failedWith(const nacar::Result<Value>& result,
                       const nacar::ErrorDefinition& definition)
{
  return !result && nacar::is(result.error(), definition);
}

inline bool gpuRequired()
{
  const auto* value = std::getenv("NACAR_REQUIRE_GPU");
  return value != nullptr && std::string_view{value} == "1";
}

inline gpu::Device requireDevice(gpu::DeviceParameters parameters = {
                                     .validation = true})
{
  auto device = gpu::Device::create(parameters);
  if (device) {
    return std::move(*device);
  }
  const auto* driverFiles = std::getenv("VK_DRIVER_FILES");
  const auto reason = std::string{device.error().definition->code} + ": " +
                      device.error().detail + " (VK_DRIVER_FILES=" +
                      (driverFiles != nullptr ? driverFiles : "unset") + ")";
  if (gpuRequired()) {
    FAIL("NACAR_REQUIRE_GPU=1 but no GPU device exists, " << reason);
  }
  SKIP("no GPU device on this host, " << reason);
  return std::move(*device);
}
}
