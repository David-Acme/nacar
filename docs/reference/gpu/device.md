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

Coverage: the four GPU test binaries cover 96.98% of `src/gpu/device.cc` lines (449 of 463), 93.28% of its branches
(125 of 134) and 97.31% of its regions. Before the fault-injection binary, the same tree gave 88.55% and 77.61%; at
1c5a6a4 it gave 87.04% and 75.37%. The brief's 90% target is met. The 14 lines not run are listed under "Uncovered
lines", each with its reason. The coverage gate's thresholds are global (`cmake/nacar-coverage-thresholds.cmake`),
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
| C2 `delta.x > 0.0` changed to `delta.x >= 0.0` | survived all three binaries. Equivalent: when `delta.x` is 0 the arc distance `length(delta) - radius` equals `delta.y - radius`, which is the box's side distance on that side. `distance` is never below that side distance (`length(outside)` already includes it, and `cornerDistance` only raises the value), so `max` returns `distance` and no output changes. Derived analytically; no test covers the equal case. |
| C3 `max` changed to `min` in `cornerDistance` | render: six cases, including the two new corner-arc parity cases |

M2 is a fresh anchor: the old one matched the quadrant-select code removed in 1c5a6a4. M8 replaces the old
"DrawParameters feature off" mutant, which cannot apply now that the device requests no feature.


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

Measured on the tree that adds `gpu-device-fault`. `src/gpu/device.cc` has 463 lines; 449 run. The other 14 fall
into two groups.

Slot map full (9 lines). `SlotMap::insert` fails only when it has `2^32 - 1` slots and no free one. Each live slot
holds a record of at least 16 bytes plus a 4-byte generation, so filling the map needs at least 85 GB, and the test
host has 30 GB. Faking the SDL handles does not help, because the device still stores one slot per handle. Those
lines stay uncovered.

| Lines | Path | Why it is not run |
| --- | --- | --- |
| 231-233 | `createBuffer`, slot map full | slot map at `2^32 - 1` live buffers (see above) |
| 263-265 | `createRenderTarget`, slot map full | slot map at `2^32 - 1` live textures (see above) |
| 347-349 | `createPipeline`, slot map full | slot map at `2^32 - 1` live pipelines (see above) |
| 82 | `findShader` returns NULL | unreachable: `nacar_embed_files` (`src/gpu/CMakeLists.txt`) always embeds the file `rect.spv` under the name the device looks up |
| 276-277 | `createPipeline`, `rect.spv` not embedded | unreachable: the same embedding, so the lookup always finds the file |
| 279-280 | `createPipeline`, embedded bytes not whole words | unreachable while slangc writes whole words. `spirv-val` rejects a file whose size is not a multiple of 4 (a one-byte truncation of the built `rect.spv` exits 1), and the build runs it on the same file when `spirv-val` is found (`src/gpu/CMakeLists.txt`, lines 3-10). Without `spirv-val`, this line rests on slangc's output, not on the build. |

The 39 lines that are SDL failures run in `gpu-device-fault` (`tests/unit/gpu-device-fault-test.cc`, 18 cases). That
binary is registered on Linux only and links with `-Wl,--wrap=SDL_<call>` for the twelve SDL calls the device makes
on those paths. Each `__wrap_` forwards to `__real_` unless a per-test switch is armed. Production targets have no
`--wrap` flag: in the Ninja file only the `nacar-test-gpu-device-fault` link edge carries it. A failed submit cancels
its command buffer instead of submitting it, so no SDL object leaks.

Lines 101-105 and 188-189 are covered by the `gpu-device-no-driver` CTest entry. It sets `VK_DRIVER_FILES` to a
file that does not exist, so the loader finds no driver, SDL returns no device, and the failed `Device::create`
tears down the video subsystem it started.

Evidence for not injecting allocator failures: a gdb run of the device test with a failing SDL allocator (SDL_SetMemoryFunctions
returning NULL) stops with SIGSEGV in `VULKAN_INTERNAL_CreateBuffer`, reached from `SDL_CreateGPUBuffer` at
`src/gpu/device.cc:224`. SDL's Vulkan backend dereferences the NULL that its own allocation returned. This is an
upstream SDL_GPU robustness issue, not a nacar defect. The fault layer therefore fails the calls themselves and never
the allocator.

## Not decided

- MSL and DXIL shaders. Metal and D3D12 backends compile only once those exist.
- Upload capacity per device (2 MiB default) and whether it should grow instead of failing with
  `upload-overflow`.
- Whether `readback` should become asynchronous. It waits for the GPU to go idle today.
- Android: the gpu module is built only for linux, windows and macos (`src/CMakeLists.txt`), because SDL is
  not linked on Android yet.
- Whether the lavapipe ICD should be selected by a CMake option instead of the `VK_DRIVER_FILES` environment
  variable in the test command.
