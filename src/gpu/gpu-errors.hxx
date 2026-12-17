#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::gpu_errors
{
inline constexpr ErrorDefinition DEVICE_UNAVAILABLE{
    .code = "gpu.device-unavailable",
    .message = "No GPU device could be created: no Vulkan driver with a usable "
               "device is installed"};

inline constexpr ErrorDefinition
    BACKEND_FAILURE{.code = "gpu.backend-failure",
                    .message =
                        "The GPU backend rejected a call; the detail names it"};

inline constexpr ErrorDefinition SHADER_UNAVAILABLE{
    .code = "gpu.shader-unavailable",
    .message = "The compiled SPIR-V for a pipeline is missing or is not a "
               "whole number of 32-bit words"};

inline constexpr ErrorDefinition
    STALE_HANDLE{.code = "gpu.stale-handle",
                 .message =
                     "A handle refers to a resource that was released or never "
                     "existed"};

inline constexpr ErrorDefinition
    INVALID_SIZE{.code = "gpu.invalid-size",
                 .message = "A buffer or render target needs a positive size"};

inline constexpr ErrorDefinition FRAME_STATE{
    .code = "gpu.frame-state",
    .message = "This call needs a frame in the other state: begin a frame, "
               "or end the open frame before reading back"};

inline constexpr ErrorDefinition UPLOAD_OVERFLOW{
    .code = "gpu.upload-overflow",
    .message = "The frame's transfer buffer cannot hold these uploads; raise "
               "the upload capacity of the device"};

inline constexpr ErrorDefinition BUFFER_TOO_SMALL{
    .code = "gpu.buffer-too-small",
    .message = "A buffer, instance list or pixel span is smaller than the "
               "operation needs"};
}
