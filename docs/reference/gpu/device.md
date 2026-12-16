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

The Vulkan backend is created with API 1.1 and a hand-declared
`VkPhysicalDeviceShaderDrawParametersFeatures` (sType 1000063000) passed through
`SDL_GPUVulkanOptions.feature_list`. The Slang compiler emits the `DrawParameters` capability for
`SV_VertexID` and `SV_InstanceID` regardless of options, and SDL's default device does not enable the
feature. Without it the pipeline shader fails validation (`VUID-VkShaderModuleCreateInfo-pCode-08740`).

## Shader build

`src/gpu/shaders/rect.slang` is compiled at build time by `slangc` (Slang 2026.24.1, from the local recipe
`conan/recipes/recipes/slang/all`, pinned by sha256 in `conandata.yml`). The compile uses
`-target spirv -profile spirv_1_3 -entry vertexMain -entry fragmentMain`. When `spirv-val` is on the path,
the build validates the output with `--target-env vulkan1.1`. The SPIR-V is embedded with
`cmake/nacar-embed.cmake` as `nacar::test::EmbeddedFile` bytes, under the name `gpuShaders`.

The shader uses instanced drawing: one draw per kind with `SV_InstanceID`, and the vertex shader reads its
rect from a storage buffer. Descriptor sets follow SDL_GPU's convention: vertex storage set 0, vertex
uniform set 1 (the viewport), and fragment storage set 2. The coverage and radius-fitting functions mirror
the CPU reference in `src/render/shape.cc`, so the two paths agree within the tolerance in the render tests.

MSL and DXIL are not produced yet. Metal is enabled in the SDL build, but a macOS device will fail at
pipeline creation until those shaders exist.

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
  (`render/paint.cc`). Scenes cover fractional edges, per-corner radii, radii larger than the box, a border
  ring, a rounded clip and translucent overlap. Every scene also has analytic pixel checks, so a bug shared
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

Coverage: the three GPU test binaries on the clang coverage build cover 85.7% of `src/gpu/device.cc` lines
(407 of 475) and 72.4% of its branches (97 of 134). The uncovered lines are almost all SDL backend-failure
branches that lavapipe never takes. The repository-wide coverage gate passes (97.3% lines), but the brief's
90% line target for this module is not met. See "Not decided".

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

## Not decided

- MSL and DXIL shaders. Metal and D3D12 backends compile only once those exist.
- Coverage target for `src/gpu`. 85.7% of lines are reached with lavapipe. Getting to 90% needs failure
  injection in SDL's backend, which SDL does not survive: a failing SDL allocator makes
  `SDL_CreateGPUBuffer` dereference NULL (`VULKAN_INTERNAL_CreateBuffer`, SIGSEGV), so the device cannot turn
  that case into an error and no test can drive it.
- Upload capacity per device (2 MiB default) and whether it should grow instead of failing with
  `upload-overflow`.
- Whether `readback` should become asynchronous. It waits for the GPU to go idle today.
- Android: the gpu module is built only for linux, windows and macos (`src/CMakeLists.txt`), because SDL is
  not linked on Android yet.
- Vulkan API version above 1.1. The device requests 1.1 with the draw-parameters feature.
- Whether the lavapipe ICD should be selected by a CMake option instead of the `VK_DRIVER_FILES` environment
  variable in the test command.
