# nacar::gpu device

Module `gpu`: `src/gpu/` with the public-facing header `src/gpu/device.hxx`, the instance layout in
`src/gpu/rect-instance.hxx`, the error catalog in `src/gpu/gpu-errors.hxx`, and the Slang shader in
`src/gpu/shaders/rect.slang`. It sits at layer 1, above `platform` and below `render`, and depends only on
`base-error`, `base-memory` and SDL3.

## Interface

`gpu::Device` is a move-only class. Its state lives behind a pimpl, so no SDL type appears in the header.
Callers hold handles, never pointers:

- `BufferHandle`, `TextureHandle` and `PipelineHandle` are generational handles (`memory::SlotHandle`
  from `base/memory/slot-map.hxx`). A released or never-issued handle is stale: any call that receives one
  returns `gpu.stale-handle`. It never dereferences it.
- `createBuffer(bytes)` returns a storage buffer. `createRenderTarget(width, height)` returns an RGBA8
  unorm colour target. `createPipeline(PipelineKind::rect)` returns the rect pipeline.
- `uploadRects` copies `RectInstance` records into the frame's transfer buffer and then into a GPU buffer.
- `drawRects` runs one render pass over the target. It draws `count` instances with one
  `SDL_DrawGPUPrimitives` call (6 vertices per instance).
- `readback` copies a target to CPU memory. The caller passes a span, and the device does not allocate.

A frame is `beginFrame`, then any number of `uploadRects` and `drawRects`, then `endFrame`. Calls out of
order return `gpu.frame-state`. Every failure is a `Result<T>` with a code from the `gpu.*` catalog:
`device-unavailable`, `backend-failure`, `shader-unavailable`, `stale-handle`, `invalid-size`,
`frame-state`, `upload-overflow` and `buffer-too-small`.

`RectInstance` is 112 bytes (seven `float4`s: box, radii, fill, border, clip, clip radii, params), checked by
a `static_assert`. Fill and border colours are premultiplied in the shader, not on the CPU.

## Backend

The device is built on SDL_GPU (SDL 3.4.16, Conan option `gpu`). Desktop builds enable the `vulkan`
option on Linux and Windows and the `metal` option on macOS. `directx` stays off on Windows.

SDL video must be initialised for SDL_GPU to work. `Device::create` starts the video subsystem when it is
not already running, forcing the `offscreen` driver through `SDL_HINT_OVERRIDE` so no window or dialog
opens. The override matters because `SDL_VIDEODRIVER` may name real drivers in the environment. The
subsystem is quit in the destructor only when the device started it.

The Vulkan backend uses SDL's default options: Vulkan API 1.0, with no feature chain and no
`SDL_GPUVulkanOptions`. The shaders need no optional Vulkan feature. The vertex shader uses `SV_VulkanVertexID`
and `SV_VulkanInstanceID`, so no `DrawParameters` capability is declared (see Shader build). Before that change
the device had to request API 1.1 and enable `shaderDrawParameters` through a hand-declared feature struct, and
without the feature the pipeline failed validation with `VUID-VkShaderModuleCreateInfo-pCode-08740`.

## Shader build

`src/gpu/shaders/rect.slang` is compiled at build time by `slangc` (Slang 2026.24.1, from the local recipe
`conan/recipes/recipes/slang/all`, pinned by sha256 in `conandata.yml`). The compile uses
`-target spirv -profile spirv_1_0 -entry vertexMain -entry fragmentMain`. When `spirv-val` is on the path,
the build validates the output with `--target-env vulkan1.0`. The SPIR-V is embedded with
`cmake/nacar-embed.cmake` as `nacar::test::EmbeddedFile` bytes, under the name `gpuShaders`.

The shader uses instanced drawing: one draw per kind, and the vertex shader reads its rect from a storage
buffer. It takes the vertex and instance indices from `SV_VulkanVertexID` and `SV_VulkanInstanceID`, which are
Vulkan's `VertexIndex` and `InstanceIndex`. `SV_VertexID` and `SV_InstanceID` are `VertexIndex - BaseVertex`
and `InstanceIndex - BaseInstance` in SPIR-V, and that subtraction pulls in the `DrawParameters` capability.
That capability needs SPIR-V 1.3, which needs Vulkan 1.1, and a device created without the draw-parameters
feature fails validation (`VUID-VkShaderModuleCreateInfo-pCode-08740`). The Vulkan indices equal the rect index
only when the first vertex and the first instance are 0. `drawRects` passes 0 for both to
`SDL_DrawGPUPrimitives`, and no caller can change them.
 Descriptor sets follow SDL_GPU's convention: vertex storage set 0, vertex
uniform set 1 (the viewport), and fragment storage set 2. The coverage and radius-fitting functions mirror
the CPU reference in `src/render/shape.cc`, so the two paths agree within the tolerance in the render tests.

MSL and DXIL are not produced yet. Metal is enabled in the SDL build, but a macOS device will fail at
pipeline creation until those shaders exist.

The HLSL/DXIL shader will need `SV_VertexID` and `SV_InstanceID` when it lands, because the `SV_Vulkan*`
built-ins are not supported for HLSL.

## Frame pacing

Two frames are in flight. Each has a persistent upload transfer buffer (`DEFAULT_UPLOAD_CAPACITY`, 2 MiB,
set per device) and a fence. `beginFrame` waits on the fence of the frame that last used the slot, then
acquires a command buffer. `endFrame` submits and keeps the fence for that slot. The upload copy uses
`cycle = true`. Frames allocate nothing once warm: no transfer buffers are created per frame, and the
`readback` download buffer is created on first use per target.

`readback` waits for the GPU to go idle before copying, so it is a synchronisation point. It is not a
pacing tool.

SDL takes 32-bit sizes. `createBuffer`, the upload capacity and the render-target readback size are checked
against `UINT32_MAX` (the render-target check divides, so `width * height * 4` cannot overflow), and
return `gpu.invalid-size`. Without the check a larger `size_t` would truncate in SDL while the device record kept
the full size.

## Test strategy

The GPU tests run on lavapipe (Mesa's software Vulkan driver), always with `VK_DRIVER_FILES` pointing at
`lvp_icd.json`. This matters on machines with a hardware driver, which the default loader would otherwise
pick. The tests live in:

- `tests/unit/gpu-device-test.cc`: error codes, headless clear and readback of a 37-pixel-wide target
  (an odd width checks the row pitch), zero sizes, stale handles, frame-state order, upload and transfer
  capacity, and frames in flight.
- `tests/unit/gpu-render-test.cc`: the same display lists are drawn on the GPU and on the CPU reference
  (`render/paint.cc`). Scenes cover fractional edges, per-corner radii, radii larger than the box, a 9x9 rect
  whose corner arc crosses the centre line, a 9x9 lens of two such arcs, a border ring, a rounded clip and
  translucent overlap. Every scene also has analytic pixel checks, so a bug shared
  by both paths still fails. The tolerance is 2 per channel.
- `tests/alloc/gpu-device-alloc-test.cc`: 100 frames of 1,000 instances after warm-up, counting
  `operator new` through `nacar::test::allocationCount()` and SDL's allocations through
  `SDL_SetMemoryFunctions`. Both must stay constant. The test runs with validation off: with the
  validation layer on, the layer's own C++ code calls `operator new` about 60 times per frame, which
  measures the layer and not nacar.

Validation: device creation with `validation = true` sets SDL's debug mode, which loads
`VK_LAYER_KHRONOS_validation`. The CTest entries set `VK_LAYER_SETTINGS_PATH` to a file written at
configure time (`info,warn,error,perf`, logging to stdout), and `FAIL_REGULAR_EXPRESSION`
`Validation (Error|Warning|Performance)`. A validation message fails the test even when every Catch2
assertion passes.

Leaks under AddressSanitizer: the first `vkCreateInstance` and the first physical-device query in a process
make the Vulkan loader and lavapipe allocate state that lives for the whole process (a `pthread_once` in the
driver). LeakSanitizer reports that state as direct leaks. It is one allocation pair per process whatever the
number of devices: measured, 256 bytes in 2 allocations with one device and with two. The three GPU test
binaries compile `tests/support/gpu-lsan-suppressions.cc`, which defines LeakSanitizer's
`__lsan_default_suppressions` hook. The symbol name is reserved, so the function has a camelCase name and an
`asm` label. The hook suppresses the two SDL frames that make those calls and the driver's worker threads
(`asan_thread_start`). A planted leak without those frames is still reported, so leaks in nacar code are not
hidden. An environment variable was not used: `nacar_unit_test` forwards one `ENVIRONMENT` value per test.

Coverage: the three GPU test binaries on the clang coverage build cover 87.4% of `src/gpu/device.cc` lines
(415 of 475) and 75.4% of its branches (101 of 134). The repository-wide gate passes (97.3% lines). The brief's
90% target for this module is not met; the floor the auditor accepted is 85% lines and 75% branches (the measured
branch figure rounded down). `cmake/nacar-coverage-thresholds.cmake` holds only global thresholds, so this floor is
recorded here and is not enforced by the gate. The uncovered lines and what would make each one run are listed in
"Uncovered lines".

Skipping: `gpu_test::requireDevice` skips the case when no device can be created, and fails it when
`NACAR_REQUIRE_GPU=1`. CI sets `NACAR_REQUIRE_GPU=1` in the jobs that install lavapipe.

## Mutation self-check

Eight mutants were applied to the committed sources, one at a time, and the GPU test binaries were rebuilt
and run. Each one was restored afterwards. Every mutant was killed:

| Mutant | Killed by |
| --- | --- |
| stale-handle check off (`drawRects`) | `released and default handles are stale and never crash` (SIGSEGV) |
| corner radius swapped (top-right and bottom-right in `rect.slang`) | `per-corner radii match the CPU reference and clip the corners` |
| clip ignored (`clipCoverage = 1`) | `a rounded clip cuts fills and borders like the CPU reference` |
| premultiplication dropped (fill) | `translucent rects over each other composite like the CPU reference` |
| fence wait skipped (`waitForSlot`) | validation: `VUID-vkResetFences-pFences-01123` in `gpu-device` (the Catch2 cases pass) |
| readback row pitch wrong (`pixels_per_row + 1`) | `headless device clears a target and reads back every pixel` (also render and alloc crash) |
| transfer buffer recreated per frame | `steady-state GPU frames allocate nothing from the C++ or SDL heap` (SDL allocation count) |
| DrawParameters feature off | validation: `VUID-VkShaderModuleCreateInfo-pCode-08740` (six `gpu-device` cases fail on the regex; the Catch2 cases pass) |

The last two mutants were caught by the validation regex, not by a Catch2 assertion, and the regex result
was checked through CTest. The frames-in-flight case in `gpu-device-test.cc` does not catch a missing fence
wait by itself on lavapipe.

## Measured numbers

Release build (`-O2`, LTO), lavapipe through `VK_DRIVER_FILES=.../lvp_icd.json`, validation off, five
samples per number, median reported. The machine is a development host, not a CI runner, and lavapipe runs
on the CPU, so these numbers measure the software path and say nothing about a hardware GPU.

| Measure | Median | Samples (ms or bytes) |
| --- | --- | --- |
| Device creation (SDL video, Vulkan instance and device, lavapipe) | 58.0 ms | 75.6, 50.7, 54.8, 58.0, 63.8 |
| Frame of 10,000 rects at 1280x720: begin, upload 1.12 MB, one draw, end, readback 3.69 MB | 26.7 ms | 27.0, 26.5, 26.7, 26.4, 33.9 |
| GPU bytes per instance | 112 | `sizeof(RectInstance)` |
| Upload staging bytes per instance | 112 | written into the frame's transfer buffer |
| Readback bytes per frame at 1280x720 | 3,686,400 | 4 bytes per pixel |

Binary size. SDL 3.4.16 with `gpu` and `vulkan` on, against the same build with them off:

- SDL static archive, stripped: 2,244,028 to 2,502,828 bytes (+258,800, +11.5%). Unstripped: 3,840,918 to
  4,350,068 bytes (+509,150, +13.3%).
- `nacar-test-platform`, stripped, release: 3,318,768 to 3,581,104 bytes (+262,336, +7.9%).
- `nacar-test-gpu-device`, stripped, release: 3,490,960 bytes. The GPU layer itself adds the rest, and it is
  not split out here.

## Uncovered lines

Lines of `src/gpu/device.cc` at commit 509760a that no test reaches. Each SDL row is a branch that runs only when
that SDL call returns failure, which lavapipe does not do. The error is the one the device returns. Rows marked
"unreachable" cannot run in any build: the embedded shader is fixed at build time.

| Lines | Path | What must fail | Error |
| --- | --- | --- | --- |
| 82 | `findShader` returns NULL | the embedded set lacks `rect.spv` (unreachable) | `gpu.shader-unavailable` (line 291) |
| 108-112 | `~Impl` when `device` is NULL and video was started | `SDL_CreateProperties` (187) or `SDL_CreateGPUDeviceWithProperties` (203) fails, after video started | the error of that create |
| 157-158 | `waitForSlot` | `SDL_WaitForGPUFences` on a slot's fence | `gpu.backend-failure` |
| 178-179 | `Device::create` video start | `SDL_InitSubSystem(SDL_INIT_VIDEO)` | `gpu.device-unavailable` |
| 187-188 | `Device::create` properties | `SDL_CreateProperties` returns 0 | `gpu.backend-failure` |
| 203-204 | `Device::create` device | `SDL_CreateGPUDeviceWithProperties` returns NULL | `gpu.device-unavailable` |
| 215-216 | `Device::create` frame upload buffer | `SDL_CreateGPUTransferBuffer` returns NULL | `gpu.backend-failure` |
| 241-242 | `createBuffer` | `SDL_CreateGPUBuffer` returns NULL | `gpu.backend-failure` |
| 246-248 | `createBuffer` slot | `SlotMap::insert` has no free index; `SDL_ReleaseGPUBuffer` runs | `memory.slot-map-full` (passed through) |
| 273-274 | `createRenderTarget` | `SDL_CreateGPUTexture` returns NULL | `gpu.backend-failure` |
| 278-280 | `createRenderTarget` slot | `SlotMap::insert` full; `SDL_ReleaseGPUTexture` runs | `memory.slot-map-full` (passed through) |
| 291-292 | `createPipeline` | the embedded set lacks `rect.spv` (unreachable) | `gpu.shader-unavailable` |
| 294-295 | `createPipeline` | the embedded blob is not whole 32-bit words (unreachable) | `gpu.shader-unavailable` |
| 310-311 | `createPipeline` vertex shader | `SDL_CreateGPUShader` (vertex) returns NULL | `gpu.backend-failure` |
| 322-324 | `createPipeline` fragment shader | `SDL_CreateGPUShader` (fragment) returns NULL; vertex shader released | `gpu.backend-failure` |
| 358-359 | `createPipeline` | `SDL_CreateGPUGraphicsPipeline` returns NULL | `gpu.backend-failure` |
| 362-364 | `createPipeline` slot | `SlotMap::insert` full; `SDL_ReleaseGPUGraphicsPipeline` runs | `memory.slot-map-full` (passed through) |
| 412-413 | `beginFrame` | `waitForSlot` fails (row 157) | `gpu.backend-failure` |
| 416-417 | `beginFrame` | `SDL_AcquireGPUCommandBuffer` returns NULL | `gpu.backend-failure` |
| 448-449 | `uploadRects` | `SDL_MapGPUTransferBuffer` (upload) returns NULL | `gpu.backend-failure` |
| 523-524 | `endFrame` | `SDL_SubmitGPUCommandBufferAndAcquireFence` returns NULL | `gpu.backend-failure` |
| 552-553 | `readback` download buffer | `SDL_CreateGPUTransferBuffer` (download) returns NULL | `gpu.backend-failure` |
| 556-557 | `readback` | `SDL_WaitForGPUIdle` returns false | `gpu.backend-failure` |
| 560-561 | `readback` | `SDL_AcquireGPUCommandBuffer` returns NULL | `gpu.backend-failure` |
| 584-585 | `readback` | `SDL_SubmitGPUCommandBufferAndAcquireFence` returns NULL | `gpu.backend-failure` |
| 589-590 | `readback` | `SDL_WaitForGPUFences` returns false | `gpu.backend-failure` |
| 594-595 | `readback` | `SDL_MapGPUTransferBuffer` (download) returns NULL | `gpu.backend-failure` |

Evidence for the SDL row: a gdb run of the device test with a failing SDL allocator (SDL_SetMemoryFunctions
returning NULL) stops with SIGSEGV in `VULKAN_INTERNAL_CreateBuffer`, reached from `SDL_CreateGPUBuffer` at
`src/gpu/device.cc:239`. SDL's Vulkan backend dereferences the NULL that its own allocation returned. This is an
upstream SDL_GPU robustness issue, not a nacar defect.

## Not decided

- MSL and DXIL shaders. Metal and D3D12 backends compile only once those exist.
- Coverage target for `src/gpu`. 87.4% of lines are reached with lavapipe, against the brief's 90%. The
  auditor accepted 85% lines and 75% branches as the floor. Going higher needs failure injection in SDL's
  backend, and SDL does not survive it: a failing SDL allocator makes `SDL_CreateGPUBuffer` dereference NULL
  (`VULKAN_INTERNAL_CreateBuffer`, SIGSEGV). That is an upstream SDL robustness issue. The device cannot turn
  it into an error, and no test can drive those branches.
- Upload capacity per device (2 MiB default) and whether it should grow instead of failing with
  `upload-overflow`.
- Whether `readback` should become asynchronous. It waits for the GPU to go idle today.
- Android: the gpu module is built only for linux, windows and macos (`src/CMakeLists.txt`), because SDL is
  not linked on Android yet.
- Whether the lavapipe ICD should be selected by a CMake option instead of the `VK_DRIVER_FILES` environment
  variable in the test command.
