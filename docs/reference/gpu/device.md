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

Coverage: the three GPU test binaries, and the `gpu-device-no-driver` CTest entry, cover 88.55% of
`src/gpu/device.cc` lines (410 of 463) and 77.61% of its branches (104 of 134). At 1c5a6a4, before that entry,
the figures were 87.04% (403 of 463) and 75.37% (101 of 134). The brief's 90% target is not met: 417 lines are
needed. The 53 lines not run are SDL failures, a full slot map, or unreachable code, and "Uncovered lines" lists
each with the SDL call behind it. The coverage gate's thresholds are global (`cmake/nacar-coverage-thresholds.cmake`),
so this module figure is recorded here and is not enforced.

Skipping: `gpu_test::requireDevice` skips the case when no device can be created, and fails it when
`NACAR_REQUIRE_GPU=1`. CI sets `NACAR_REQUIRE_GPU=1` in the jobs that install lavapipe.

## Mutation self-check

Eleven mutants were applied to `src/gpu` at 8c9ba15, one at a time. The clang debug build rebuilt, the three GPU
test binaries ran, and each mutant was restored afterwards (`git status` was clean after the last one). The
driver reads the Catch2 JUnit reports, so a CTest validation-regex kill appears as "survived" in its output and is
checked against the log by hand, as noted below.

| Mutant | Killed by |
| --- | --- |
| M1 stale-handle check off (`drawRects`) | device: `released and default handles are stale and never crash` (SIGSEGV) |
| M2 top-right corner radius takes the bottom-right radius (`rect.slang`, the `(1, -1)` call) | render: `per-corner radii match the CPU reference and clip the corners`, `two corner arcs that cross the centre line form a lens like the CPU reference` |
| M3 clip ignored (`clipCoverage = 1`) | render: `a rounded clip cuts fills and borders like the CPU reference` |
| M4 premultiplication dropped (fill) | render: `translucent rects over each other composite like the CPU reference` |
| M5 fence wait skipped (`waitForSlot`) | CTest validation regex: `VUID-vkResetFences-pFences-01123` in the device log. The Catch2 cases pass. |
| M6 readback row pitch wrong (`pixels_per_row + 1`) | device: `headless device clears a target and reads back every pixel`; render and alloc crash (SIGSEGV) |
| M7 transfer buffer recreated per frame | alloc: `steady-state GPU frames allocate nothing from the C++ or SDL heap`; device and render pass |
| M8 `SV_VulkanVertexID` changed back to `SV_VertexID` | build: spirv-val rejects `OpCapability DrawParameters` at `--target-env vulkan1.0` (`Invalid SPIR-V binary version 1.3`) before any test runs |
| C1 corner dropped (the `(1, 1)` call removed) | render: `a rounded clip cuts fills and borders like the CPU reference`, `per-corner radii match the CPU reference and clip the corners`, `two corner arcs that cross the centre line form a lens like the CPU reference`, `a border ring matches the CPU reference and sits over the fill`, `radii larger than the box are scaled like the CPU reference` |
| C2 `delta.x > 0.0` changed to `delta.x >= 0.0` | survived all three binaries. Equivalent mutant, see below. |
| C3 `max` changed to `min` in `cornerDistance` | render: six cases, including the two new corner-arc parity cases |

M2 is a fresh anchor: the old one matched the quadrant-select code removed in 1c5a6a4. M8 replaces the old
"DrawParameters feature off" mutant, which cannot apply now that the device requests no feature.

C2 is equivalent. When `delta.x` is 0, the arc distance `length(delta) - radius` equals `delta.y - radius`, which
is the box's side distance on that side. `distance` is never below that side distance, because the box distance
includes it and `cornerDistance` only raises the value. So `max` returns `distance` either way, and the mutant
changes no output. This argument is analytic; no test was written for the equal case.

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

Measured at 8c9ba15. `src/gpu/device.cc` has not changed since 1c5a6a4, so these line numbers are current. 53 of
463 lines are not run by the GPU test binaries on lavapipe. They fall into three kinds:

- SDL failure (39 lines). A row runs only when the named SDL call returns NULL or false. Probed on lavapipe: SDL
  accepts a transfer buffer of size 0, and lavapipe accepts buffers up to `UINT32_MAX` bytes, a 65536-wide render
  target and an upload capacity of `UINT32_MAX` bytes. No size the API accepts makes these calls fail.
- Slot map full (9 lines). `SlotMap::insert` fails only with 2^32 - 1 live handles of one kind. The device has no
  parameter that lowers that limit.
- Unreachable (5 lines). The embedded set always holds `rect.spv`, and slangc emits whole 32-bit words.

Lines 101-105 and 188-189 are covered by the `gpu-device-no-driver` CTest entry. It sets `VK_DRIVER_FILES` to a
file that does not exist, so the loader finds no driver, SDL returns no device, and the failed `Device::create`
tears down the video subsystem it started.

| Lines | Path | What must fail | Error |
| --- | --- | --- | --- |
| 82 | `findShader` returns NULL | unreachable: the embedded set always has `rect.spv` | `gpu.shader-unavailable` (line 291) |
| 150-151 | `waitForSlot` | `SDL_WaitForGPUFences` on a slot's fence returns false | `gpu.backend-failure` |
| 171-172 | `Device::create` video start | `SDL_InitSubSystem(SDL_INIT_VIDEO)` | `gpu.device-unavailable` |
| 175-176 | `Device::create` properties | `SDL_CreateProperties` returns 0 | `gpu.backend-failure` |
| 200-201 | `Device::create` frame upload buffer | `SDL_CreateGPUTransferBuffer` returns NULL | `gpu.backend-failure` |
| 226-227 | `createBuffer` | `SDL_CreateGPUBuffer` returns NULL | `gpu.backend-failure` |
| 231-233 | `createBuffer` slot | slot map full; `SDL_ReleaseGPUBuffer` runs | `memory.slot-map-full` (passed through) |
| 258-259 | `createRenderTarget` | `SDL_CreateGPUTexture` returns NULL | `gpu.backend-failure` |
| 263-265 | `createRenderTarget` slot | slot map full; `SDL_ReleaseGPUTexture` runs | `memory.slot-map-full` (passed through) |
| 276-277 | `createPipeline` | `rect.spv` not embedded (unreachable) | `gpu.shader-unavailable` |
| 279-280 | `createPipeline` | embedded bytes not whole words (unreachable) | `gpu.shader-unavailable` |
| 295-296 | `createPipeline` vertex shader | `SDL_CreateGPUShader` returns NULL | `gpu.backend-failure` |
| 307-309 | `createPipeline` fragment shader | `SDL_CreateGPUShader` returns NULL; vertex shader released | `gpu.backend-failure` |
| 343-344 | `createPipeline` | `SDL_CreateGPUGraphicsPipeline` returns NULL | `gpu.backend-failure` |
| 347-349 | `createPipeline` slot | slot map full; `SDL_ReleaseGPUGraphicsPipeline` runs | `memory.slot-map-full` (passed through) |
| 397-398 | `beginFrame` | `waitForSlot` fails (rows 150-151) | `gpu.backend-failure` (passed through) |
| 401-402 | `beginFrame` | `SDL_AcquireGPUCommandBuffer` returns NULL | `gpu.backend-failure` |
| 433-434 | `uploadRects` | `SDL_MapGPUTransferBuffer` (upload) returns NULL | `gpu.backend-failure` |
| 508-509 | `endFrame` | `SDL_SubmitGPUCommandBufferAndAcquireFence` returns NULL | `gpu.backend-failure` |
| 537-538 | `readback` download buffer | `SDL_CreateGPUTransferBuffer` (download) returns NULL | `gpu.backend-failure` |
| 541-542 | `readback` | `SDL_WaitForGPUIdle` returns false | `gpu.backend-failure` |
| 545-546 | `readback` | `SDL_AcquireGPUCommandBuffer` returns NULL | `gpu.backend-failure` |
| 569-570 | `readback` | `SDL_SubmitGPUCommandBufferAndAcquireFence` returns NULL | `gpu.backend-failure` |
| 574-575 | `readback` | `SDL_WaitForGPUFences` returns false | `gpu.backend-failure` |
| 579-580 | `readback` | `SDL_MapGPUTransferBuffer` (download) returns NULL | `gpu.backend-failure` |

Evidence for the SDL rows: a gdb run of the device test with a failing SDL allocator (SDL_SetMemoryFunctions
returning NULL) stops with SIGSEGV in `VULKAN_INTERNAL_CreateBuffer`, reached from `SDL_CreateGPUBuffer` at
`src/gpu/device.cc:224`. SDL's Vulkan backend dereferences the NULL that its own allocation returned. This is an
upstream SDL_GPU robustness issue, not a nacar defect.

## Not decided

- MSL and DXIL shaders. Metal and D3D12 backends compile only once those exist.
- Coverage target for `src/gpu`. 90% of lines is not met: 88.55% (410 of 463). Seven more lines must run. Each of
  the 53 lines not run is an SDL failure, a full slot map, or unreachable, so no input or environment closes them.
  Two routes remain: link-time wrapping of the listed SDL calls in the GPU test binary (`-Wl,--wrap`, untested,
  adds link flags to the test targets), or accept the measured figure. Injecting allocation failures is not a
  route, because SDL does not survive one (see "Uncovered lines").
- Upload capacity per device (2 MiB default) and whether it should grow instead of failing with
  `upload-overflow`.
- Whether `readback` should become asynchronous. It waits for the GPU to go idle today.
- Android: the gpu module is built only for linux, windows and macos (`src/CMakeLists.txt`), because SDL is
  not linked on Android yet.
- Whether the lavapipe ICD should be selected by a CMake option instead of the `VK_DRIVER_FILES` environment
  variable in the test command.
