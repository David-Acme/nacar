# nacar::gpu device

Module `gpu`: `src/gpu/` with the public-facing header `src/gpu/device.hxx`, the instance layout in
`src/gpu/rect-instance.hxx`, the error catalog in `src/gpu/gpu-errors.hxx`, the shader format choice in
`src/gpu/shader-format.hxx` and `.cc`, and the Slang shader in `src/gpu/shaders/rect.slang`. It sits at layer 1, above `platform` and below `render`, and depends only on
`base-error`, `base-memory` and SDL3.

## Interface

`gpu::Device` is a move-only class. Its state lives behind a pimpl, so no SDL type appears in the header.
Callers hold handles, never pointers:

- `BufferHandle`, `TextureHandle` and `PipelineHandle` are generational handles (`memory::SlotHandle`
  from `base/memory/slot-map.hxx`). A released or never-issued handle is stale: any call that receives one
  returns `gpu.stale-handle`. It never dereferences it.
- `createBuffer(bytes)` returns a storage buffer. `createRenderTarget(width, height)` returns an RGBA8
  unorm colour target. `createPipeline(PipelineKind::rect)` and `createPipeline(PipelineKind::shadow)` return the
rect and shadow pipelines.
- `upload` copies raw bytes into the frame's transfer buffer and then into a GPU buffer. `uploadRects` is
  `upload` over `RectInstance` records.
- `drawPass` runs one render pass over the target. Each `DrawBatch` (pipeline, instance buffer, `first`, `count`)
  is one instanced draw of 6 vertices per instance. The batch pushes `first` to the shader as a uniform, so one
  pass draws several runs from one upload. `drawRects` is `drawPass` with one batch.
- `statistics()` returns the upload, pass and draw counts since the device was created.
- `readback` copies a target to CPU memory. The caller passes a span, and the device does not allocate.

A frame is `beginFrame`, then any number of `upload` and `drawPass` calls, then `endFrame`. Calls out of
order return `gpu.frame-state`. Every failure is a `Result<T>` with a code from the `gpu.*` catalog:
`device-unavailable`, `backend-failure`, `shader-unavailable`, `shader-format-mismatch`, `stale-handle`,
`invalid-size`, `frame-state`, `upload-overflow` and `buffer-too-small`.

`RectInstance` is 144 bytes: seven `float4`s (box, radii, fill, border, clip, clip radii, params), then the gradient
start and end as a `float4` and the gradient range as a `uint4` (kind, first stop, stop count). `ShadowInstance` is
112 bytes and `GradientStopInstance` is 32 bytes. Each size is checked by a `static_assert`. Fill and border colours are premultiplied in the shader, not on the CPU.

## Backend

The device is built on SDL_GPU (SDL 3.4.16, Conan option `gpu`). Desktop builds enable `vulkan` on Linux and
Windows, `metal` on macOS, and `directx` on Windows (`conanfile.py`; SDL's DirectX code is zlib-licensed, and its
binary-size cost is under Measured numbers).

nacar passes no driver name to SDL. `Device::create` tells SDL which shader formats it can supply, with the
`SDL_PROP_GPU_DEVICE_CREATE_SHADERS_{SPIRV,DXIL,METALLIB}_BOOLEAN` properties, from the formats embedded for the
platform (see Shader build). SDL then creates the device with the backend it chooses. After creation, nacar checks
that the device accepts one of those formats; if it does not, `Device::create` returns `gpu.shader-format-mismatch`
and destroys the device.

SDL video must be initialised for SDL_GPU to work. `Device::create` starts the video subsystem when it is
not already running, choosing the driver through `SDL_HINT_OVERRIDE` so no window or dialog opens. The
override matters because `SDL_VIDEODRIVER` may name real drivers in the environment. The subsystem is quit
in the destructor only when the device started it.

The driver comes from a per-platform source file selected in CMake:

- macOS (`headless-video-macos.cc`) starts the `cocoa` driver with `SDL_HINT_MAC_BACKGROUND_APP` set to `1`,
  so the process gets no dock icon and no menu bar. SDL's Metal backend refuses to load without a video
  driver that can create a Metal view (`METAL_PrepareDriver` in `SDL_gpu_metal.m` checks `Metal_CreateView`),
  and the `offscreen` driver has none.
- Every other platform (`headless-video.cc`) uses the `offscreen` driver. Headless Metal on iOS, outside a
  running `UIApplication`, is not verified yet.

Both hints are reset once `SDL_InitSubSystem` returns, so a window the application opens later uses the
normal driver choice.

The Vulkan backend requests Vulkan API 1.1 through `SDL_GPUVulkanOptions` (`VULKAN_API_VERSION_1_1` in
`device.cc`) and no feature chain. Vulkan 1.1 is the floor of SPIR-V 1.3 (ADR 0037, amendment). A driver that
offers only Vulkan 1.0 fails device creation. The shaders need no optional Vulkan feature. The vertex shader uses
`SV_VulkanVertexID` and `SV_VulkanInstanceID`, so no `DrawParameters` capability is declared (see Shader build).
Without that choice the pipeline would need `shaderDrawParameters` enabled through a feature struct, and without the
feature it fails validation with `VUID-VkShaderModuleCreateInfo-pCode-08740`.

## Shader build

`src/gpu/shaders/shadow.slang` is the shadow pipeline and `src/gpu/shaders/common.slang` holds the code both
modules share: the `View` uniform, the byte arithmetic that mirrors the CPU renderer (`mul255`, `levelOf`,
premultiplication), and the target macros. `src/gpu/shader-format.cc` names the files per format and pipeline.

`src/gpu/shaders/rect.slang` is compiled at build time by `slangc` (Slang 2026.24.1, from the local recipe
`conan/recipes/recipes/slang/all`, pinned by sha256 in `conandata.yml`). `src/gpu/CMakeLists.txt` writes the files
into `generated/shaders` and embeds them with `nacar_embed_files(... NAMESPACE nacar::gpu::shaders ...)`, so the
table is `nacar::gpu::shaders::gpuShaders()`. Each platform builds the formats it can use:

| Platform | Embedded files | SDL format | slangc command |
| --- | --- | --- | --- |
| Linux | `rect.spv`, `shadow.spv` (both stages) | SPIR-V | `-target spirv -profile spirv_1_3`, then `spirv-val --target-env vulkan1.1`, which is required (configure fails without it) |
| Windows | `rect.spv`, `rect.vertex.dxil`, `rect.fragment.dxil` | SPIR-V and DXIL | `-target dxil -profile sm_6_0 -DNACAR_TARGET_D3D12`, one stage per compile |
| macOS | `rect.vertex.metallib`, `rect.fragment.metallib` | Metal library | `-target metallib -DNACAR_TARGET_METAL`, one stage per compile |

The DXIL compile needs DXC, which nacar builds from source (`conan/recipes/recipes/dxc/all`, ADR 0037); no
Microsoft binary is used. The Windows rules pass the directory of the DXC library to `slangc` with `-dxc-path`,
found through the Conan tool path, so the build does not depend on the shell environment. Windows also embeds
SPIR-V for the case where SDL chooses the Vulkan backend.

The macOS compile needs Xcode's `metal` compiler, which Xcode 26 ships as a separate Metal Toolchain component
that is mounted on first use. CMake finds it once at configure time with `xcrun --sdk macosx --find metal` and runs
`metal -v`, the same probe `slangc` uses, which must print `Apple metal version`. Configuration stops with an error
when either step fails. The rules pass the compiler's directory to `slangc` with `-metal-path`. Without it, each
`slangc` process runs `xcrun` and `metal -v` again, and two stages compiled in parallel on a fresh CI runner can
race on the toolchain mount: one of them then fails with `failed to load downstream compiler 'metal'`.

`embeddedShaderFormats` (`src/gpu/shader-format.cc`) sets a format only when both stage files are embedded.
`chooseShaderFormat` takes the first format in the order DXIL, Metal library, SPIR-V that is both embedded and
reported by `SDL_GetGPUShaderFormats`. `createPipeline` loads the blobs for that format (`selectShaderBlobs`); a
missing stage file, or a SPIR-V file whose size is not a multiple of four bytes, returns `gpu.shader-unavailable`.

`rect.slang` guards each entry point with `NACAR_STAGE_VERTEX` or `NACAR_STAGE_FRAGMENT`. A module-wide compile
with both entries reports false register overlaps between the stages (E39001). The D3D12 and Metal targets name
their resource slots by register number. Metal takes its buffer index from the register number, and
`[[vk::binding]]` does not change it.

Resource slots, as SDL_GPU expects them:

- SPIR-V: vertex storage in set 0, vertex uniform (the viewport) in set 1, fragment storage in set 2.
- DXIL: vertex storage `t0` in space 0, vertex uniform `b0` in space 1, fragment storage `t0` in space 2.
- Metal: vertex storage in buffer 1, vertex uniform in buffer 0, fragment storage in buffer 0 (checked in the
  slangc output: `vertexInstances_1 [[buffer(1)]]`, `view_1 [[buffer(0)]]`, `fragmentInstances_0 [[buffer(0)]]`).

The SPIR-V vertex shader uses `SV_VulkanVertexID` and `SV_VulkanInstanceID`, so no `DrawParameters` capability is
declared. `SV_VertexID` and `SV_InstanceID` are `VertexIndex - BaseVertex` and `InstanceIndex - BaseInstance` in
SPIR-V, and that subtraction pulls in the `DrawParameters` capability. That capability needs SPIR-V 1.3, which needs
Vulkan 1.1, and a device created without the draw-parameters feature fails validation
(`VUID-VkShaderModuleCreateInfo-pCode-08740`). The Vulkan indices equal the rect index only when the first vertex and
the first instance are 0. `drawRects` passes 0 for both to `SDL_DrawGPUPrimitives`, and no caller can change them.
The DXIL and Metal shaders use `SV_VertexID` and `SV_InstanceID`, which equal the rect index under the same 0 base.

The coverage and radius-fitting functions mirror the CPU reference in `src/render/shape.cc`, so the two paths agree
within the tolerance in the render tests.

The SPIR-V output is byte-identical to the output before E7 (`cmp` on the debug build).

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

The GPU tests run on lavapipe (Mesa's software Vulkan driver), so a hardware driver on the host is never loaded. `cmake/nacar-lavapipe.cmake` resolves the manifest at configure time: `VK_DRIVER_FILES` if it is set, otherwise the first `lvp_icd.json` or `lvp_icd.<processor>.json` in the loader's default search directories. The Vulkan loader documents those directories as `$XDG_CONFIG_HOME` (fallback `$HOME/.config`), `$XDG_CONFIG_DIRS` (fallback `/etc/xdg`), `/etc`, `$XDG_DATA_HOME` (fallback `$HOME/.local/share`) and `$XDG_DATA_DIRS` (fallback `/usr/local/share/:/usr/share/`), each with `/vulkan/icd.d` appended, and says that `VK_DRIVER_FILES` replaces the search (colon-separated on Linux). The source is `docs/LoaderDriverInterface.md` in KhronosGroup/Vulkan-Loader. The lavapipe manifest name differs by distribution: Ubuntu noble `mesa-vulkan-drivers` ships `lvp_icd.x86_64.json`, Fedora `mesa-vulkan-drivers` ships `lvp_icd.x86_64.json`, Arch `vulkan-swrast` ships `lvp_icd.json`, and Gentoo installs both `lvp_icd.x86_64.json` and `lvp_icd.i686.json` (Gentoo bug 818019). The openSUSE package list was not verified. Each GPU CTest entry receives the resolved path through `ENVIRONMENT_MODIFICATION`. With no manifest found, the entries point at a path that does not exist, the device cases skip, and `NACAR_REQUIRE_GPU=1` turns the skip into a failure. The tests live in:

- `tests/unit/gpu-device-test.cc`: error codes, headless clear and readback of a 37-pixel-wide target
  (an odd width checks the row pitch), zero sizes, stale handles, frame-state order, upload and transfer
  capacity, and frames in flight.
- `tests/unit/gpu-render-test.cc`: the same display lists are drawn on the GPU and on the CPU reference
  (`render/paint.cc`). Scenes cover fractional edges, per-corner radii, radii larger than the box, a 9x9 rect
  whose corner arc crosses the centre line, a 9x9 lens of two such arcs, a border ring, a rounded clip and
  translucent overlap. Every scene also has analytic pixel checks, so a bug shared
  by both paths still fails. The bound is 2 per channel per record whose bounds cover the pixel. ADR 0040 derives it; the measured worst
difference is 1.
- `tests/alloc/gpu-device-alloc-test.cc`: 100 frames of 1,000 instances after warm-up, counting
  `operator new` through `nacar::test::allocationCount()` and SDL's allocations through
  `SDL_SetMemoryFunctions`. Both must stay constant. The test runs with validation off: with the
  validation layer on, the layer's own C++ code calls `operator new` about 60 times per frame, which
  measures the layer and not nacar.
- `tests/unit/gpu-shader-format-test.cc`: 9 cases with synthetic blobs and no device: the table embeds both formats,
  a format counts only with both stage files, the blob is chosen per format, the preferred format is DXIL, a device
  that accepts no embedded format returns `gpu.shader-format-mismatch`, a SPIR-V blob that is not whole words returns
  `gpu.shader-unavailable`, and the Metal format needs its files.
- `tests/unit/gpu-device-test.cc`: "each platform embeds exactly the shader formats it builds", which checks the
  table on the platform it runs on.
- `tests/cmake/embed-namespace-check.cmake`: 8 CTest cases (`cmake-embed-namespace-*`) for the `NAMESPACE` argument
  (default, qualified, single name, digit first, trailing and leading `::`, empty, and a space). The empty value was
  accepted until the check quoted its operand.
- `tests/unit/embed-files-test.cc`: "a NAMESPACE argument places the table in that namespace".

Validation: device creation with `validation = true` sets SDL's debug mode, which loads
`VK_LAYER_KHRONOS_validation`. The CTest entries set `VK_LAYER_SETTINGS_PATH` to a file written at
configure time (`info,warn,error,perf`, logging to stdout), and `FAIL_REGULAR_EXPRESSION`
`Validation (Error|Warning|Performance)`. A validation message fails the test even when every Catch2
assertion passes.

Validation discovery: CTest finds the cases when it runs (`DISCOVERY_MODE PRE_TEST` in `cmake/nacar-module.cmake`, the Catch2 3.16.1 `catch_discover_tests` mode in `extras/Catch.cmake`). The regex therefore reaches the generated `_include.cmake` and `_tests.cmake` files as a bracket string and never a `cmd.exe` command line, where `|` is a pipe; the POST_BUILD mode failed that way on clang-cl. Measured on the ASan tree: a planted `Validation Error:` line made its entry fail with `Error regular expression found in output. Regex=[Validation (Error|Warning|Performance)]`, and both generated files carry the regex.

Leaks under AddressSanitizer: the first `vkCreateInstance` and the first physical-device query in a process make the Vulkan loader and lavapipe allocate state that lives for the whole process (a `pthread_once` in the driver). LeakSanitizer reports that state as direct leaks. It is one allocation pair per process whatever the number of devices: measured, 256 bytes in 2 allocations with one device and with two. SDL unloads the loader when a device is destroyed or fails to create, and the loader dlcloses lavapipe, so LeakSanitizer prints those frames as `<unknown module>` at exit. `tests/support/gpu-lsan-suppressions.cc` keeps the modules mapped. A Catch2 listener (`testRunStarting`) runs before the first test in every process, so every single-case `ctest` process is covered, including a create that fails. It creates one device with validation off and walks the loaded objects with `dl_iterate_phdr`. Each named object is promoted with `dlopen(name, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE)`. dlopen(3) says RTLD_NOLOAD returns a handle only for an object that is already loaded, and RTLD_NODELETE keeps the object from being unloaded at dlclose() (man7.org, DESCRIPTION). The walk pins what the loader actually loaded, so the listener does not parse the manifest. The walk runs in the listener and not in `requireDevice`, because the failed-create case in `gpu-device-fault` never reaches a successful create. `src/gpu` has no pinning code.

The four GPU test binaries compile the hook `__lsan_default_suppressions` from the same file. Its patterns name modules only: `leak:libvulkan.so.1` and `leak:libvulkan_lvp.so`. No SDL or thread-start frame is suppressed, so a leak made in a thread that a test starts is reported. Measured on the ASan tree with `ctest -R`: a planted main-thread leak and a planted `std::thread` leak (64 bytes each, removed afterwards) both fail, with LeakSanitizer frames in `gpu-device-test.cc`. Removing the pin from the listener makes 45 of the 46 GPU CTest entries fail, with `<unknown module>` frames; with the pin restored all 46 pass. `tests/CMakeLists.txt` adds the hook only for Linux, so MSVC, clang-cl, MinGW and macOS never compile it. macOS is excluded on purpose: the `asm("__lsan_default_suppressions")` label names the ELF symbol as written, and Mach-O C symbols carry a leading underscore, so on macOS the label would define `__lsan_default_suppressions` while the runtime looks up `___lsan_default_suppressions`. The hook would be silently dead there, and both lists name only lavapipe modules, which exist only on Linux. The macOS argument follows the Mach-O C-symbol convention; it was not run on macOS. Microsoft's AddressSanitizer page lists `/fsanitize=leak` among the sanitizers MSVC does not provide (learn.microsoft.com/cpp/sanitizers/asan). LLVM's LeakSanitizer page lists Linux, macOS, Android, Fuchsia and NetBSD (clang.llvm.org/docs/LeakSanitizer.html).

Races under ThreadSanitizer: lavapipe is uninstrumented. TSan sees only the pthread calls it makes, not its plain loads and stores or its futex-based synchronization. A report such as `pthread_mutex_destroy` against `pthread_mutex_lock` therefore has the nacar binary's interceptor as frame #0 and a `libvulkan_lvp.so` frame as frame #1 (measured). The file `tests/support/gpu-lsan-suppressions.cc` defines `__tsan_default_suppressions`, which TSan parses on every run (compiler-rt `tsan_suppressions.cpp`, `InitializeSuppressions`). Its only rule is `race:libvulkan_lvp.so`. TSan matches a `race` pattern against the function, file and module of each frame (`tsan_suppressions.cpp`, `IsSuppressed`, lines 96-106) in every stack the report carries (`tsan_rtl_report.cpp`, lines 685-692): the current and previous memory-access stacks, the attached stacks, the creation stack of each thread involved, and each global variable's name and module. So a report is hidden when any of those stacks has a frame in `libvulkan_lvp.so`, on either side of the race. That covers a race where one access is made by lavapipe, a nacar access reached through a lavapipe frame (for example a callback), a race on a thread that lavapipe created, and a race on a global defined in `libvulkan_lvp.so`. The middle two can hide a nacar-only race, so that is a real residual risk, not measured. It is accepted because TSan cannot model lavapipe's ordering anyway: lavapipe is not instrumented, and Mesa's `simple_mtx` and fence waits use raw futex calls (`src/util/futex.h`, `syscall(SYS_futex, ...)`). I read those lines from a Chromium mirror of Mesa, because the cgit and GitLab pages were not reachable from the build host. A report with a lavapipe frame is therefore a report about ordering TSan cannot see. A planted race in nacar test code is still reported (below).

Other rules were tried on the same TSan tree and rejected. `race_top:libvulkan_lvp.so` (the wiki's top-frame-only form, which matches only the first frame of each stack) left 4 reports on the device binary and 2 on render, and the top frame of the first report is the interceptor in the nacar binary. `called_from_lib:libvulkan_lvp.so` (the wiki's rule for an uninstrumented library, which "suppresses all interceptors in a particular library" (github.com/google/sanitizers/wiki/ThreadSanitizerSuppressions), implemented by `InitializeLibIgnore` in `tsan_interceptors_posix.cpp`, lines 232-243, and by `ScopedInterceptor`, lines 300-301) makes TSan ignore every interceptor call made from lavapipe, so lock acquires and releases made there are not seen. It produced 15 lock-order-inversion reports on the device and fault binaries and 2 on render, even with `deadlock:libvulkan_lvp.so` added, because those cycles run through `libvulkan.so.1` and `libLLVM`, which a lavapipe-named rule does not match. `deadlock:libvulkan_lvp.so` is not needed: the race rule alone leaves zero reports, so that line was removed.

Measured: with the rule, the TSan ctest set of the 45 GPU entries passes with `VK_DRIVER_FILES` unset in the shell and `NACAR_REQUIRE_GPU=1`, 100% passed and 0 TSan reports. With the rule removed, the device binary exits 66 with 4 reports and render exits 66 with 2, all with `libvulkan_lvp.so` frames. A planted race in `gpu-device-test.cc` (a `std::thread` and the test body writing one int without synchronization) exits 66 with one report at `gpu-device-test.cc:577` and no lavapipe frame.

Direct runs must set `VK_DRIVER_FILES` to a lavapipe manifest, for example `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json`. Without it the loader enumerates every installed ICD, and this host also has the Intel, Intel HasVK, Nouveau and Radeon manifests, so the tests would run on a hardware driver. The test support does not write the environment, which `docs/decisions/0006-environment-reads.md` forbids, so the listener cannot set the variable. CTest always sets it through `ENVIRONMENT_MODIFICATION`, and the `gpu-device-no-driver` entry points it at a path that does not exist. Measured with `VK_DRIVER_FILES` set to the lavapipe manifest and the binaries run directly under ASan with `NACAR_REQUIRE_GPU` unset: `nacar-test-gpu-device` passed 18 cases (5184 assertions), `nacar-test-gpu-device-fault` 18 cases (33 assertions), `nacar-test-gpu-render` 8 cases (191 assertions) and `nacar-test-gpu-device-alloc` 1 case (7 assertions). Each exited 0 with no LeakSanitizer report.

Coverage (measured before E7; not re-measured, because E7 moved shader selection out of `device.cc`): the four GPU test binaries cover 96.98% of `src/gpu/device.cc` lines (449 of 463), 93.28% of its branches
(125 of 134) and 97.31% of its regions. Before the fault-injection binary, the same tree gave 88.55% and 77.61%; at
1c5a6a4 it gave 87.04% and 75.37%. The brief's 90% target is met. The 14 lines not run are listed under "Uncovered
lines", each with its reason. The coverage gate's thresholds are global (`cmake/nacar-coverage-thresholds.cmake`),
so this module figure is recorded here and is not enforced.

Skipping: `gpu_test::requireDevice` skips the case when no device can be created, and fails it when
`NACAR_REQUIRE_GPU=1`. Which CI jobs set it, and why, is under "CI jobs and the device they need".

## Render GPU backend

`src/render/gpu/` draws a `render::DisplayList` through `gpu::Device`. ADR 0040 has the batching, the
tolerance derivation and the measurements. Its tests are `nacar-test-gpu-render` (equivalence with the CPU renderer,
20 cases), `nacar-test-render-gpu-alloc` (100 steady frames with zero allocations) and `nacar-bench-render-gpu`
(10,000 rects). Masks are not drawn; the backend returns `render-gpu.mask-unsupported` for them.

## CI jobs and the device they need

`NACAR_REQUIRE_GPU=1` makes a missing device a failure. Without it, `requireDevice` in
`tests/support/gpu-test-support.hxx` skips the test (lines 37-40). Only the jobs that must have a device set it:

- Linux with lavapipe (`.github/workflows/ci.yml`): the `distributions` rows with `lavapipe: true` (line 163),
  `sanitizers` (line 205) and `coverage` (line 271). The job installs lavapipe and points `VK_DRIVER_FILES` at it.
- macOS arm64, `macos-15` (`.github/workflows/platforms.yml`, matrix field `require_gpu: true`, step at line 405):
  set through `GITHUB_ENV`. ADR 0032 says the GPU tests "must fail there when no device is created".
- macOS Intel, `macos-15-intel` (`require_gpu: false`): not set. ADR 0032 measured its Metal device as Mac1 and
  Common2. SDL 3.4.16 refuses a device without Mac2 unless the app opts in to Mac1
  (`src/gpu/metal/SDL_gpu_metal.m` lines 4547-4571). nacar does not opt in: that would make the job pass by changing
  what it tests, which ADR 0031 forbids. ADR 0032 keeps this job on the CPU renderer.
- iOS simulator (`ios-simulator`): not set, and the gpu module is not built for iOS (`src/CMakeLists.txt` line 9
  builds `gpu` only for linux, windows and macos). The simulator GPU reports no family, and SDL does not support the
  simulator (libsdl-org/SDL #11692; #16930 is the request to opt in).
- Windows native and MinGW under Wine (`platforms.yml`): not set. Neither installs lavapipe, so the device cases skip.
  Whether a Windows host creates a Vulkan device depends on its installed driver, and that was not measured.
- Android (`android-emulator`, `android-build`): not set, and the gpu module is not built (`src/CMakeLists.txt`
  line 9).

The macOS rows follow ADR 0032, `docs/decisions/0032-apple-testing-without-a-mac.md` (status Accepted, 2026-12-16,
wave3 commit `ab5602b`; this branch does not contain it yet). Its measurements came from `apple-probe.yml` runs
49862862496 and 49862871475 on 2026-12-16. The table in ADR 0032 records `macos-26` (arm64) and `macos-15-intel`.
It does not record `macos-15` (arm64), which the `require_gpu: true` rows depend on. The first CI run on that runner
is the check: if no device is created, the job fails, as the ADR requires.

Windows without a hardware GPU (read from the SDL 3.4.16 source, not run on a Windows host):

- Since E7 nacar names no driver, so SDL chooses the backend from the formats nacar offers. On Windows those are
  DXIL and SPIR-V. Before E7 the device named `vulkan` and only Vulkan was tried; that no longer applies. Which
  backend SDL picks on a host without a GPU was not measured here, because no Windows host was available.
- If the environment sets `SDL_GPU_DRIVER=direct3d12`, the D3D12 backend still refuses WARP for nacar's shaders.
  It takes adapter 0 with no software-adapter check (`src/gpu/d3d12/SDL_gpu_d3d12.c` lines 8612-8620). The
  Windows 11 fast path that returns early at line 8638 needs `!needs_64UAVs`, which is false because nacar does not
  set the fewer-resource-slots property. The backend then rejects a device with neither DXIL nor DXBC (lines
  8698-8700). Before E7 nacar supplied SPIR-V only, so that rejection applied to nacar's device. Since E7 nacar
  also supplies DXIL, so the rejection no longer applies. Whether the D3D12 backend accepts the device on a
  WARP-only host was not measured.

## Mutation self-check

Eleven mutants were applied to `src/gpu` one at a time. For each one the clang debug build rebuilt and the three
GPU test binaries ran, and each mutant was restored afterwards. The first run was at 8c9ba15. The rerun on the final HEAD (69656a3, after the startup pin) gives the same kills as the rerun at c3856ed, and M5 is killed by Catch2 (see its row). The driver reads the
Catch2 JUnit reports, so a CTest validation-regex kill appears as "survived" in its output and is checked against the
log by hand, as noted below.

| Mutant | Killed by |
| --- | --- |
| M1 stale-handle check off (`drawRects`) | device: `released and default handles are stale and never crash` (SIGSEGV) |
| M2 top-right corner radius takes the bottom-right radius (`rect.slang`, the `(1, -1)` call) | render: `per-corner radii match the CPU reference and clip the corners`, `two corner arcs that cross the centre line form a lens like the CPU reference` |
| M3 clip ignored (`clipCoverage = 1`) | render: `a rounded clip cuts fills and borders like the CPU reference` |
| M4 premultiplication dropped (fill) | render: `translucent rects over each other composite like the CPU reference` |
| M5 fence wait skipped (`waitForSlot`) | device: `frames in flight keep each uploaded instance until its draw runs`, failing at c3856ed in two runs (28 and 40 validation messages) and at 69656a3 (31); the count varies. At 8c9ba15 the Catch2 cases passed and only the CTest validation regex `VUID-vkResetFences-pFences-01123` killed it (1 message). The outcome varies with timing under load; the cause was not isolated. |
| M6 readback row pitch wrong (`pixels_per_row + 1`) | device: `headless device clears a target and reads back every pixel`; render and alloc crash (SIGSEGV) |
| M7 transfer buffer recreated per frame | alloc: `steady-state GPU frames allocate nothing from the C++ or SDL heap`; device and render pass |
| M8 `SV_VulkanVertexID` changed back to `SV_VertexID` | survives (equivalent): it builds, because spirv-val at `vulkan1.1` accepts `DrawParameters`, and all 378 assertions of `gpu-render` pass. The two semantics differ only by the first-vertex offset, and the device always draws with first vertex 0 (`SDL_DrawGPUPrimitives(..., 0, 0)` in `src/gpu/device.cc`) |
| C1 corner dropped (the `(1, 1)` call removed) | render: `a rounded clip cuts fills and borders like the CPU reference`, `per-corner radii match the CPU reference and clip the corners`, `two corner arcs that cross the centre line form a lens like the CPU reference`, `a border ring matches the CPU reference and sits over the fill`, `radii larger than the box are scaled like the CPU reference` |
| C2 `delta.x > 0.0` changed to `delta.x >= 0.0` | survived all three binaries. Equivalent: when `delta.x` is 0 the arc distance `length(delta) - radius` equals `delta.y - radius`, which is the box's side distance on that side. `distance` is never below that side distance (`length(outside)` already includes it, and `cornerDistance` only raises the value), so `max` returns `distance` and no output changes. Derived analytically; no test covers the equal case. |
| C3 `max` changed to `min` in `cornerDistance` | render: six cases, including the two new corner-arc parity cases |

M2 is a fresh anchor: the old one matched the quadrant-select code removed in 1c5a6a4. M8 replaces the old
"DrawParameters feature off" mutant, which cannot apply now that the device requests no feature.


### Shader format mutants (E7)

Each mutant was applied to the worktree in place, the build and the named tests ran, and the file was restored
(sha256 checked). The script and its logs are `build/scratch-mutants/run-mutant.sh` and `build/scratch-mutants/logs/`.

| Mutant | Build | Killed by |
| --- | --- | --- |
| M1 vertex stage takes the fragment blob (`selectShaderBlobs`) | builds | `gpu-shader-format` (exit 42). Not killed by device or render on Linux, because SPIR-V has one blob for both stages, so the mutant changes nothing there. |
| M2 mismatch check removed (`chooseShaderFormat` counts `supported \| set.format`) | builds | `gpu-shader-format` (exit 42) |
| M3 DXIL dropped from the format table | builds | `gpu-shader-format` (exit 42) |
| M4 SPIR-V whole-word check removed | builds | `gpu-shader-format` (exit 42) |
| M5 SPIR-V preferred over DXIL in `chooseShaderFormat` | builds | `gpu-shader-format` (exit 42) |
| M6 vertex file alone counts as an embedded format | builds | `gpu-shader-format` (exit 42) |
| M7 fragment entry renamed (`fragmentMainX`) | builds | `gpu-device`, `gpu-render` and `gpu-device-fault` (exit 42 each) |
| M8 SPIR-V fragment set collides (binding 1) | builds | `gpu-device` and `gpu-render` crash (SIGSEGV, 139). `gpu-shader-format` does not run the shader, so it does not kill M8. |
| M9 `NAMESPACE` argument ignored (`cmake/nacar-embed.cmake`) | `device.cc` fails to compile | the build, and `cmake-embed-namespace-qualified` and `cmake-embed-namespace-single` fail |

Not tested on Linux: the DXIL register-space change and the Metal entry names. They need DXC output (see the DXIL
proof in ADR 0037) and macOS respectively.

## Measured numbers

Measured for E7 on the development host, which is not a CI runner and was shared with other builds, so the
timings are not quiet-machine numbers. Device creation is `Device::create` with validation off, on lavapipe
(`VK_DRIVER_FILES=.../lvp_icd.json`), release build. Each process takes five samples and reports their median;
three processes were run:

| Run | Samples (ms) | Median (ms) |
| --- | --- | --- |
| 1 | 160.3, 95.0, 90.7, 115.9, 98.1 | 98.1 |
| 2 | 159.6, 105.0, 80.3, 84.3, 91.0 | 91.0 |
| 3 | 111.0, 105.3, 110.0, 201.6, 94.8 | 110.0 |

Shader blobs, release build:

| Format | Blob | Bytes |
| --- | --- | --- |
| SPIR-V (Linux) | `rect.spv`, one blob for both stages | 16,440 |
| DXIL (Windows) | `rect.vertex.dxil` | 4,680 |
| DXIL (Windows) | `rect.fragment.dxil` | 6,560 |
| Metal (macOS) | `rect.vertex.metallib`, `rect.fragment.metallib` | not measured: needs macOS |

Library sizes, stripped with `strip --strip-all`, release, base `d41710c` against this branch:

| Artifact | Before | After | Change |
| --- | --- | --- | --- |
| `libnacar.so` (C API) | 14,232 | 14,232 | 0, byte-identical: this library does not link the GPU module |
| `libnacar_gpu.a` | 277,528 | 325,996 | +48,468 (+17.5%); the release objects are LTO bytecode, so this is not the linked code size |

SDL DirectX on Windows (`sdl.directx = True`): the binary-size cost is not measured, because no Windows build
runs on this host.

Measured before E7, not re-measured by E7 (E7 does not change these paths):

| Measure | Median | Samples (ms or bytes) |
| --- | --- | --- |
| Frame of 10,000 rects at 1280x720: begin, upload 1.12 MB, one draw, end, readback 3.69 MB | 26.7 ms | 27.0, 26.5, 26.7, 26.4, 33.9 |
| GPU bytes per rect instance | 144 | `sizeof(RectInstance)`, after the gradient fields were added; the 26.7 ms row above predates this |
| Upload staging bytes per rect instance | 144 | written into the frame's transfer buffer |
| Readback bytes per frame at 1280x720 | 3,686,400 | 4 bytes per pixel |

Binary size of SDL on Linux, before E7, unchanged by E7 (the Linux SDL options are unchanged). SDL 3.4.16 with
`gpu` and `vulkan` on, against the same build with them off:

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
| 82 | `findShader` returns NULL | removed by E7: the device no longer looks up one file by name (`src/gpu/shader-format.cc` selects the format and its stage files) |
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

- Metal and D3D12 are built but not run on hardware. The metallib needs macOS and the D3D12 run needs Windows, so
  their shader code is checked only by slangc's output and by the DXIL validator (ADR 0037).
- Upload capacity per device (2 MiB default) and whether it should grow instead of failing with
  `upload-overflow`.
- Whether `readback` should become asynchronous. It waits for the GPU to go idle today.
- Android: the gpu module is built only for linux, windows and macos (`src/CMakeLists.txt`), because SDL is
  not linked on Android yet.
- Whether the lavapipe ICD should be selected by a CMake option instead of the `VK_DRIVER_FILES` environment
  variable in the test command.
