# S1: render backend (SDL_GPU, raw Vulkan, CPU reference)

Status: spike result, 2026-12-15. Feeds ADR 0009 (Proposed).

## Question

Should nacar own a GPU layer (Vulkan, Metal and D3D12 behind a thin interface)
or build on SDL3's SDL_GPU? The spike draws the same instanced scene on SDL_GPU
and on raw Vulkan, offscreen only, and compares CPU cost, GPU cost, memory,
binary size and code size. Pixels are checked against a CPU reference renderer.
Partial presentation and idle requirements are researched per platform, because
SDL_GPU's exposure of them decides whether it can serve as the presentation
layer too.

## Method

### Scene

Source: `spikes/s1-render/src/scene.cc`. Target 1920x1080, RGBA8 unorm,
background (23, 26, 31) / 255.

- 10,000 rounded rects: width 24 to 120, height 16 to 60, corner radius 0 to
  min(w, h) / 2, border 0 to 3 px, fill alpha at least 0.6, border alpha at
  least 0.8, per-instance clip of plus or minus 6 px.
- 10,000 box shadows: sigma 2 to 6, offset y + 4, quad = box plus or minus
  4 sigma, fill alpha 0.45, per-instance clip.
- 2,000 glyph quads: 24x24 cells from a 512x512 R8 atlas of 441 procedural 5x7
  glyphs. Quads are 1:1 texel-aligned. Alpha is atlas value times fill alpha.
  Clip shrinks by 0 to 4 px.
- Instance record: 8 float4 = 128 bytes, held in storage buffers.

### Shader

Source: `spikes/s1-render/shaders/primitives.slang`. One vertex entry
(`vsMain`, corners from `SV_VertexID`, instance from `SV_InstanceID`, y-up NDC)
and three fragment entries (`fsShadow`, `fsRect`, `fsGlyph`). Blend is
premultiplied: ONE / ONE_MINUS_SRC_ALPHA. Compiled to SPIR-V 1.3 by Slang
(`spikes/s1-render/tools/slang-compile.cc`, linked against the pinned slangpy
wheel). `spirv-val --target-env vulkan1.1` passes for all four modules.

Descriptor layout, read from the SPIR-V with `spirv-dis`: vertex instances at
set 0 binding 0, view uniform at set 1 binding 0, fragment shadow and rect
instances at set 2 binding 0, glyph instances at set 2 binding 1, atlas at
set 2 binding 0. The same SPIR-V feeds SDL_GPU and raw Vulkan.

### CPU reference

Source: `spikes/s1-render/src/reference.cc`. Single-threaded, naive, same math
as the shader, 8-bit quantization after each blend. Draw order: clear, all
shadows, all rects, all glyphs.

### Backends

- `bench-sdlgpu` (`spikes/s1-render/src/bench-sdlgpu.cc`). SDL 3.4.16 from
  Conan, static, video, gpu and vulkan subsystems only. Offscreen video driver,
  SDL_GPU device with SPIR-V, three pipelines, two frames in flight, readback
  through a transfer buffer. Vulkan options (API 1.1 plus shaderDrawParameters)
  are on by default; `--no-vulkan-options` turns them off.
- `bench-vulkan` (`spikes/s1-render/src/bench-vulkan.cc`). Vulkan 1.3 instance
  on the system loader 1.4.363. Device with dynamicRendering and
  shaderDrawParameters. Descriptor sets follow the SDL convention above.
  Viewport has negative height to match y-up NDC. Two frames in flight, one
  render target per frame slot, timestamp query pool, staging upload, readback.
- `bench-cpu` (`spikes/s1-render/src/bench-cpu.cc`). Times the reference
  renderer.

### Metrics

- `cpu_record_submit_ms`: wall time to record and submit one frame. Summary
  over 300 frames.
- `pipelined_frame_ms_mean`: total wall time divided by frames, with two frames
  in flight. Includes GPU time.
- `isolated_frame_ms`: submit to fence wait for one frame, 30 samples.
- `gpu_timestamp_frame_ms` (Vulkan only): begin and end timestamps around the
  frame's command buffer. SDL_GPU exposes no timestamp API (checked in
  `SDL_gpu.h`, SDL 3.4.20 system header).
- `app_resource_bytes`: instance buffers, atlas and target. Same formula in both
  backends, excludes staging and readback.
- `gtt_delta_*`, `vram_delta_*`: deltas of the amdgpu `mem_info_*` counters in
  sysfs.
- `vmhwm_kb`: peak resident set of the process.

### Protocol

- GPU backends: 300 measured frames, 30 warmup frames, 30 isolated samples per
  run.
- Five runs per backend, interleaved SDL, Vulkan, SDL, Vulkan and so on. Two
  extra runs of SDL with `--no-vulkan-options`.
- CPU reference: 10 measured frames and 2 warmup frames per run, five runs.
  Deviation from the 300/30 default: one reference frame takes about 4.8 s, so
  300 frames would take about 25 minutes per run.
- Every run compares its readback with the CPU reference.
- Reported values: median across runs of each run's median, and the min to max
  range across runs. Aggregation: `spikes/s1-render/tools/summarize-runs.py`.
  Runner: `spikes/s1-render/tools/run-measurements.sh`.
- Every bench command runs under `~/.local/bin/nacar-capped` with
  `DISPLAY`, `WAYLAND_DISPLAY`, `SDL_VIDEODRIVER` and `SDL_VIDEO_DRIVER`
  unset. `bench-sdlgpu` also unsets them in-process and forces the offscreen
  driver. No window was opened.

## Machine and versions

Captured from this machine on 2026-12-15.

- CPU: AMD Ryzen 7 5825U with Radeon Graphics (Zen 3, family 25 model 80),
  8 cores, 16 threads, L1d 256 KiB, L2 4 MiB (`lscpu`).
- RAM: 31,485 MiB total. The machine was shared with other agents; the 1-minute
  load average was 10 to 17 during the runs (recorded in each run's output).
- GPU: AMD Radeon Graphics (RADV RENOIR), integrated, deviceID 0x15e7, Mesa
  26.2.7-arch1.1, driver 26.2.7, conformance 1.4.5.3, device apiVersion 1.4.354,
  instance 1.4.363 (`vulkaninfo --summary`, run with DISPLAY unset:
  "skipping surface info").
- Kernel: Linux 6.18.63-2-lts x86_64.
- Toolchain: g++ 16.2.1 (used for all builds), clang 23.1.5 (installed, not
  used), CMake 3.31.6, Ninja, Conan 2.30.0.
- SDL: 3.4.16 from Conan Center (`sdl/3.4.16`, static). The system SDL 3.4.20
  headers were used only for the API check of `SDL_gpu.h`.
- Vulkan: Vulkan-Headers 1.4.357.0 from Conan Center. Loader
  `/usr/lib/libvulkan.so.1.4.363` (system, read-only).
- Slang: slangpy 0.43.1 wheel
  `slangpy-0.43.1-cp314-cp314-manylinux_2_34_x86_64.whl`, sha256
  `b1fa32b60f867f085e1b626232561d785f69d78950d929c2a9d704da80e2a1dd`
  (checked), library `libslang-compiler.so.0.2026.12`.
- Validation layers: only the Mesa layers are installed
  (`VK_LAYER_MESA_anti_lag`, `VK_LAYER_MESA_device_select`). The Khronos
  validation layer is not available, so Vulkan usage was not validated by a
  layer. Correctness rests on the reference comparison and `spirv-val`.

## Correctness

Every GPU run matches the CPU reference within one 8-bit level:

| run set | diff max abs channel | diff mean abs channel | channels over 1 | channels over 2 | channels total |
|---------|----------------------|-----------------------|-----------------|-----------------|----------------|
| SDL_GPU, 5 runs | 1 | 0.029614 | 0 | 0 | 8,294,400 |
| Raw Vulkan, 5 runs | 1 | 0.029614 | 0 | 0 | 8,294,400 |
| SDL_GPU, `--no-vulkan-options`, 2 runs | 1 | 0.029614 | 0 | 0 | 8,294,400 |

The residual of one level is most likely float blending on the GPU against 8-bit
quantization after each blend in the reference. This was not isolated. Both
backends show the same residual, so it does not come from the backend.

Clean rebuild check: `cmake` configured in an empty directory
(`build/scratch-s1-render/cmake-clean`) with `-DSLANG_ROOT` pointing at the
wheel. `cmake --build -j 2` gave 0 warnings and 0 errors. The raw Vulkan bench
from that tree, 20 frames, gave `diff_max_abs_channel=1`,
`diff_mean_abs_channel=0.029614`.

## Results

Five runs per backend, 300 frames each, interleaved. Values are the median of
the per-run medians, with the min to max range across runs in brackets. Times
in milliseconds.

| metric | SDL_GPU | Raw Vulkan |
|--------|---------|------------|
| `cpu_record_submit_ms` median | 0.208 [0.204, 0.217] | 0.156 [0.154, 0.164] |
| `cpu_record_submit_ms` p95 | 0.263 [0.259, 0.331] | 0.196 [0.189, 1.414] |
| `pipelined_frame_ms_mean` | 30.98 [30.43, 33.97] | 30.91 [29.68, 33.61] |
| `isolated_frame_ms` median | 29.63 [29.60, 36.57] | 29.43 [29.41, 30.36] |
| `isolated_frame_ms` p95 | 42.61 [36.19, 43.54] | 42.35 [35.99, 42.96] |
| `gpu_timestamp_frame_ms` median | not available | 29.06 [29.05, 29.09] |
| `gpu_timestamp_frame_ms` p95 | not available | 29.11 [29.11, 29.13] |
| `isolated_gpu_timestamp_ms` median | not available | 29.07 [29.06, 29.10] |

The isolated p95 is taken from 30 samples and is close to the maximum, so it is
noisy. One Vulkan run had a `cpu_record_submit_ms` p95 of 1.414 ms and a maximum
single sample of 11.44 ms. The other four runs were within 0.19 to 0.20 ms. I
attribute the outlier to machine load, but did not confirm it.

Memory, medians across five runs (bytes unless noted):

| metric | SDL_GPU | Raw Vulkan |
|--------|---------|------------|
| `app_resource_bytes` | 11,372,544 | 11,372,544 |
| `gtt_delta_device_bytes` (after device creation) | 16,785,408 | 8,192 |
| `gtt_delta_resources_bytes` (after upload) | 104,292,352 | 3,432,448 (min 352,256) |
| `vram_delta_resources_bytes` | 458,752 (299,008 to 495,616) | 21,254,144 |
| `vmhwm_kb` (peak RSS, KB) | 118,376 [117,708, 118,752] | 115,256 [115,004, 115,576] |

`app_resource_bytes` is the only memory figure that is directly comparable: it
is the sum of the instance buffers (22,000 x 128 B = 2,816,000 B), the atlas
(262,144 B) and the RGBA8 target (8,294,400 B). The sysfs GTT and VRAM deltas
are not comparable across backends: they depend on how each allocator groups
memory on this APU, and the two backends differ by 100 MB in GTT and 20 MB in
VRAM for the same app bytes. They are recorded for completeness, not used as
evidence.

CPU reference, 10 frames per run, five runs:

- `cpu_frame_ms` median 4,794.95 ms, range [4,650.16, 4,909.62]. p95 median
  5,046.31 ms.
- `scene_build_ms` median 3.04 ms.
- `vmhwm_kb` median 23,620 KB.

SDL_GPU with `--no-vulkan-options`, two runs: `pipelined_frame_ms_mean` 28.01
and 23.36, `isolated_frame_ms` median 22.40 and 22.63,
`cpu_record_submit_ms` median 0.206 and 0.196. Both runs pass the reference
check. These two runs are lower than the protocol runs for SDL_GPU
(30.98 ms pipelined), which fits the load variation described below. Two runs
are too few to say more.

Earlier smoke runs (20 frames, before the five-run protocol, not part of the
tables above): SDL_GPU `pipelined_frame_ms_mean` about 24.6 ms and isolated
median about 23.6 ms. Raw Vulkan, filtered output:

```
gpu_timestamp_frame_ms=median=16.7410 p95=18.2374 min=16.0338 max=18.8418
isolated_frame_ms=median=18.7251 p95=28.5599 min=18.6885 max=28.5599
isolated_gpu_timestamp_ms=median=16.2150 p95=16.2549 min=16.0311 max=16.2549
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
```

These smoke numbers disagree with the protocol. The raw Vulkan GPU time was
16 ms in the smoke run and 29 ms in every protocol run, for identical code.
The SDL_GPU gap in the smoke run (24 ms against 16 ms) did not appear in the
interleaved protocol, where the two backends were within 1 percent. I did not
find the cause of the change in absolute GPU time between the two sessions.
Likely candidates are GPU clock and power state on a shared APU, and the load
from other agents. Neither was sampled during the runs. The smoke data is not
used for any conclusion.

Two earlier debugging runs are excluded as invalid. One rendered the SDL_GPU
output mirrored (y-down NDC against SDL_GPU's y-up convention), which gave
about 12.8 ms and a diff of 253. The other staged the atlas from the wrong
offset in the raw Vulkan bench, which gave a diff of 251 and mean 10.2. Both were
fixed before the reported runs.

### Section 22 budget check

The only section 22 budget that applies to this spike is the desktop UI-thread
budget: p95 at most 1 ms per frame.

- Recording and submitting the frame takes p95 0.20 ms (raw Vulkan) and 0.26 ms
  (SDL_GPU), median across runs. Both are within budget with margin.
- The Vulkan p95 outlier (1.41 ms in one run) is within budget for the
  protocol's other four runs but not for that run. It is reported, not hidden.
- GPU frame time on this integrated GPU is about 29 ms for both backends. That
  is above one 60 Hz frame (16.7 ms). Both backends run the same SPIR-V, so
  the cost comes from the shaders and the scene, not from the backend choice.
  The likely cost is shadow overdraw (quads of plus or minus 4 sigma, with
  per-fragment SDF work). Per-pass timing was not measured, so this is a
  suspicion, not a finding. The GPU frame is reported without a budget
  comparison, because section 22 gives no GPU budget that applies here.

### Binary and code size

Sizes in bytes, from `size` on the Release builds and from stripped copies
(`strip -o`):

| binary | text | data | bss | stripped |
|--------|------|------|-----|----------|
| `bench-sdlgpu` (SDL static) | 2,399,746 | 72,824 | 19,288 | 2,485,160 |
| `bench-vulkan` (libvulkan dynamic) | 60,764 | 2,128 | 16 | 72,600 |
| `bench-cpu` | 37,761 | 1,664 | 16 | 51,672 |

The Vulkan bench does not include the loader, which is a system library. The SDL
bench includes all of SDL's static video, GPU and Vulkan code. These sizes
include the spike harness, so they are not hello-world sizes and cannot be
compared with the section 22 hello budget of 4 MB.

Code, non-blank lines:

| file | lines | role |
|------|-------|------|
| `src/scene.hxx`, `src/scene.cc` | 44, 122 | shared |
| `src/reference.hxx`, `src/reference.cc` | 8, 163 | shared |
| `src/harness.hxx`, `src/harness.cc` | 51, 144 | shared |
| `src/bench-cpu.cc` | 45 | CPU only |
| `src/bench-sdlgpu.cc` | 341 | SDL_GPU backend |
| `src/bench-vulkan.cc` | 604 | raw Vulkan backend |
| `shaders/primitives.slang` | 115 | shared shader |
| `tools/slang-compile.cc` | 122 | build tool |

The shared scene, reference and harness total 532 lines; the shader and build
tool add 237. The Vulkan backend is 604 lines against 341 for SDL_GPU. Most of the difference is device,
memory, descriptor and pipeline setup that SDL_GPU does here. Neither backend
has resize, swapchain or error recovery, so these counts are a floor for a
product backend.

## Presentation and idle research

Sources were fetched during this session. Where a page could not be read, the
row says so.

| platform | mechanism | damage / dirty rectangles | buffer age | notes |
|----------|-----------|---------------------------|------------|-------|
| Windows (DXGI) | `IDXGISwapChain1::Present1` with `DXGI_PRESENT_PARAMETERS` | Dirty rects and scroll rect. App must rewrite every pixel in each dirty rect and no pixel outside. `DirtyRectsCount` 0 means full frame. Scroll not supported with DISCARD or SEQUENTIAL. Not supported on multisampled swap chains. Works with flip and bitblt models. | not applicable | https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/dxgi-1-2-presentation-improvements ; https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/ns-dxgi1_2-dxgi_present_parameters |
| Vulkan | `VK_KHR_incremental_present`, `VkPresentRegionKHR` | Rectangles relative to the surface's `currentTransform`. `rectangleCount` 0 means the whole image. The fetched page used "must be presented" wording. It did not state whether the rectangles are a hint, so that point is unverified. | not applicable | https://docs.vulkan.org/refpages/latest/refpages/source/VkPresentRegionKHR.html |
| EGL | `EGL_KHR_swap_buffers_with_damage`, `eglSwapBuffersWithDamageKHR` | Rectangles in screen coordinates with bottom-left origin. Only a hint: the application must still make the whole back buffer consistent. | `EGL_EXT_buffer_age`: age counts frames since the back buffer was defined. Age 0 means contents are undefined. | https://registry.khronos.org/EGL/extensions/KHR/EGL_KHR_swap_buffers_with_damage.txt ; https://registry.khronos.org/EGL/extensions/EXT/EGL_EXT_buffer_age.txt |
| Wayland | `wl_surface.damage_buffer` (since version 4); `wl_surface.frame` callbacks | Damage in buffer coordinates. The compositor ignores damage outside the surface. Frame callbacks pace animation. | not applicable | https://wayland.app/protocols/wayland (the raw `wayland.xml` on GitLab was blocked when fetched) |
| macOS (Metal, `CAMetalLayer`) | none found | No present-with-damage API was found. Drawables do not keep their contents. The Apple pages returned only titles, so this row is partly unverified; the claims come from third-party issue reports (waterui #2558, Nucleus tao #756, gpui-ce, wgpu #2869, Flutter #138490, FLUI #3460). | not found | Unverified against Apple documentation. From memory, not checked: `presentsWithTransaction`, `framebufferOnly`, `maximumDrawableCount`, `displaySyncEnabled`. |
| SDL_GPU | none | No damage or dirty-rectangle API. Present modes only: VSYNC, IMMEDIATE, MAILBOX (`SDL_gpu.h`, SDL 3.4.20 system header; the Conan 3.4.16 header was not compared). | none | SDL_GPU owns the swapchain, so partial presentation cannot go through it. |

Idle requirement: zero frames and zero wakeups in ten minutes.

- Wayland: frame callbacks are requested only while the app animates. An idle
  client requests none, so the loop should block on events.
- Windows: no `Present1` call while nothing is dirty. The wait should block on
  the message queue. The blocking-wait API was not checked in this session.
- Vulkan and SDL_GPU: no submissions while idle, and a blocking event wait.
  SDL_WaitEvent was not checked in this session.
- macOS: paused MTKView with `setNeedsDisplay` on demand. This is secondhand
  and unverified.

Measuring idle needs a display and a long run. It was not measured.

## Not measured, and why

- Windows, macOS, iOS and Android: no runtime on this machine. Their rows above
  are research only.
- Presentation, vsync, partial presentation and idle power: need a display.
  The spike is headless.
- Per-pass GPU timing: not done. Only total frame time was taken.
- GPU clock and contention: not sampled during runs. Load average was 10 to 17
  from other agents on the same machine.
- Khronos validation layer: not installed, no sudo. See Correctness.
- Shader compile time, pipeline creation time, first-frame latency: not
  measured.
- Optimized CPU renderer: not built. The CPU reference is naive and
  single-threaded, so its 4.8 s per frame says nothing about a tuned CPU
  renderer (proposal section 11.4).
- Real text: S2 is out of scope. Glyphs come from a procedural 5x7 atlas.
- Shadows with rounded corners: not in the scene (box shadows only).
- Metal shader output: generated for `slang-compile` but not validated (no
  Metal toolchain on Linux).
- SDL_GPU behavior on other drivers: only RADV was used. Both SDL_GPU option
  modes passed on RADV. Whether a strict driver rejects the default
  configuration (shaderDrawParameters not enabled while the shader uses
  `SV_InstanceID`, which needs DrawParameters in SPIR-V) is not known.

## Judgment calls

- ADR number 0009 follows the brief. Proposal appendix C lists the GPU-layer
  decision as ADR 0013. The mismatch is recorded here and in the ADR; the
  brief's number was used.
- Slang comes from the PyPI slangpy wheel, pinned by sha256. Conan Center has
  no Slang package. GitHub release assets were not used, per the project rule
  against touching GitHub.
- Shadows use a separable erf box blur with a 4-sigma cutoff and no corner
  radius.
- Glyphs use a procedural 5x7 atlas and 1:1 texel-aligned quads. This is a
  stand-in for real rasterization, not a text benchmark.
- SDL version is Conan's 3.4.16 static build, not the system 3.4.20.
- CPU reference runs 10 frames per run (plus 2 warmup), not 300 plus 30, because
  one frame takes about 4.8 s.
- Raw Vulkan uses one target per frame slot. That avoids a write-after-write
  hazard across submissions to the same image. SDL_GPU uses one target. Its
  hazard handling is SDL's job, and it was not audited.
- Raw Vulkan frees the staging buffer before the resource sample, and creates
  the readback buffer after the timing loop, to match the SDL bench's order.
- GTT and VRAM sysfs deltas are not used for comparison. See Results.
- Both SDL_GPU option modes were run because the Vulkan options are a
  configuration risk. Both worked on RADV.

## Side effects on the machine

- `conan profile detect --force` overwrote `~/.conan2/profiles/default`. The
  previous content is unknown and was not saved. The new file is an
  auto-detected gcc 16 Release profile. It needs restoring by the owner if
  they had a custom profile.
- The environment sets `SDL_VIDEODRIVER=wayland,x11,windows`. Any SDL program
  started from that environment will try a display. The benches unset it
  in-process and every command line uses `env -u`, so no window was opened.
- Earlier, my own stuck Conan and SPIRV-Tools processes were killed. Another
  agent running Conan in the same cache was not touched.

## Recommendation

Proposed, detailed in ADR 0009:

- Use SDL_GPU as the drawing backend for F0, behind a nacar-owned device
  interface. On this machine it matched raw Vulkan within noise, and it covers
  D3D12 and Metal too.
- Do not build a raw Vulkan backend now. Its measured cost is not lower, and
  its code is larger.
- Do not expect SDL_GPU to do partial presentation. nacar needs a per-platform
  presentation layer regardless of the draw backend. That is the open
  question for the next spike.
- Re-open this decision if the presentation spike shows that per-platform
  presentation cannot coexist with SDL_GPU's swapchain, or if a controlled
  GPU-clock run shows a difference larger than 10 percent between the
  backends.

## Appendix A: commands

Build (from the worktree root):

```
cd spikes/s1-render && env -u DISPLAY -u WAYLAND_DISPLAY ~/.local/bin/nacar-capped conan install . -pr:h=profile-release.txt -pr:b=profile-release.txt -of ../../build/scratch-s1-render/conan-release --build=missing
cd ../..
env -u DISPLAY -u WAYLAND_DISPLAY ~/.local/bin/nacar-capped cmake -S spikes/s1-render -B build/scratch-s1-render/cmake-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$PWD/build/scratch-s1-render/conan-release -DSLANG_ROOT=$PWD/build/scratch-s1-render/toolchain/slang/slangpy -DCMAKE_CXX_COMPILER=g++
env -u DISPLAY -u WAYLAND_DISPLAY ~/.local/bin/nacar-capped cmake --build build/scratch-s1-render/cmake-release -j 2
```

Measurement protocol:

```
spikes/s1-render/tools/run-measurements.sh
python3 spikes/s1-render/tools/summarize-runs.py build/scratch-s1-render/runs/sdl-[1-5].txt
python3 spikes/s1-render/tools/summarize-runs.py build/scratch-s1-render/runs/vk-[1-5].txt
python3 spikes/s1-render/tools/summarize-runs.py build/scratch-s1-render/runs/cpu-[1-5].txt
```

Each bench run, for example:

```
env -u DISPLAY -u WAYLAND_DISPLAY -u SDL_VIDEODRIVER -u SDL_VIDEO_DRIVER ~/.local/bin/nacar-capped build/scratch-s1-render/cmake-release/bench-sdlgpu --shaders build/scratch-s1-render/cmake-release/shaders --reference build/scratch-s1-render/run/ref-smoke.rgba
```

The reference file the runs compare against is made by:

```
env -u DISPLAY -u WAYLAND_DISPLAY -u SDL_VIDEODRIVER -u SDL_VIDEO_DRIVER ~/.local/bin/nacar-capped build/scratch-s1-render/cmake-release/bench-cpu --frames 1 --warmup 0 --dump build/scratch-s1-render/run/ref-smoke.rgba
```

It was regenerated during the write-up to a second path and compared with `cmp`:
the two files are byte-identical.

Hardware and toolchain:

```
lscpu
env -u DISPLAY -u WAYLAND_DISPLAY vulkaninfo --summary
g++ --version ; clang++ --version ; ~/.local/bin/cmake --version ; conan --version
size build/scratch-s1-render/cmake-release/bench-cpu build/scratch-s1-render/cmake-release/bench-sdlgpu build/scratch-s1-render/cmake-release/bench-vulkan
strip -o <dir>/<name> build/scratch-s1-render/cmake-release/<name>
grep -cv '^\s*$' <file>
```

Shader and SDL facts:

```
spirv-dis build/scratch-s1-render/cmake-release/shaders/<stage>.spv
spirv-val --target-env vulkan1.1 build/scratch-s1-render/cmake-release/shaders/<stage>.spv
```

## Appendix B: raw run outputs

Every run file from the protocol, unmodified. Files are in
`build/scratch-s1-render/runs/` in the worktree, which is git-ignored, so the
text is kept here.


### cpu-1.txt

```
backend=cpu-reference
scene_build_ms=2.933904
instances_shadow=10000
instances_rect=10000
instances_glyph=2000
instance_bytes=128
load_avg_1=12.360000
cpu_frame_ms=median=4909.6190 p95=5352.4320 min=3916.2258 max=5352.4320
frames=10
vmhwm_kb=23632
vmrss_before_kb=3996
vmrss_after_kb=23632
```

### cpu-2.txt

```
backend=cpu-reference
scene_build_ms=3.040649
instances_shadow=10000
instances_rect=10000
instances_glyph=2000
instance_bytes=128
load_avg_1=13.410000
cpu_frame_ms=median=4683.9367 p95=4817.8580 min=4596.0749 max=4817.8580
frames=10
vmhwm_kb=23604
vmrss_before_kb=3984
vmrss_after_kb=23604
```

### cpu-3.txt

```
backend=cpu-reference
scene_build_ms=3.574737
instances_shadow=10000
instances_rect=10000
instances_glyph=2000
instance_bytes=128
load_avg_1=13.070000
cpu_frame_ms=median=4811.7385 p95=5155.1445 min=4660.4092 max=5155.1445
frames=10
vmhwm_kb=23592
vmrss_before_kb=3976
vmrss_after_kb=23592
```

### cpu-4.txt

```
backend=cpu-reference
scene_build_ms=4.592712
instances_shadow=10000
instances_rect=10000
instances_glyph=2000
instance_bytes=128
load_avg_1=12.500000
cpu_frame_ms=median=4794.9549 p95=5046.3112 min=4447.8287 max=5046.3112
frames=10
vmhwm_kb=23644
vmrss_before_kb=3968
vmrss_after_kb=23644
```

### cpu-5.txt

```
backend=cpu-reference
scene_build_ms=2.978236
instances_shadow=10000
instances_rect=10000
instances_glyph=2000
instance_bytes=128
load_avg_1=12.830000
cpu_frame_ms=median=4650.1585 p95=4878.9640 min=4507.3512 max=4878.9640
frames=10
vmhwm_kb=23620
vmrss_before_kb=3988
vmrss_after_kb=23620
```

### sdl-1.txt

```
backend=sdl_gpu
sdl_version=3.4.16
gpu_driver=vulkan
vulkan_options=api 1.1 + shaderDrawParameters
load_avg_1_start=10.360000
cpu_record_submit_ms=median=0.2083 p95=0.2629 min=0.0958 max=1.0009
frames=300
pipelined_frame_ms_mean=30.981277
isolated_frame_ms=median=29.5977 p95=42.6062 min=27.3999 max=42.7920
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
gtt_delta_device_bytes=16785408
gtt_delta_resources_bytes=104292352
gtt_delta_end_bytes=109506560
vram_delta_resources_bytes=299008
app_resource_bytes=11372544
vmrss_start_kb=4212
vmrss_end_kb=109764
vmhwm_kb=118736
load_avg_1_end=10.810000
```

### sdl-2.txt

```
backend=sdl_gpu
sdl_version=3.4.16
gpu_driver=vulkan
vulkan_options=api 1.1 + shaderDrawParameters
load_avg_1_start=11.150000
cpu_record_submit_ms=median=0.2172 p95=0.3309 min=0.0861 max=4.1763
frames=300
pipelined_frame_ms_mean=33.968373
isolated_frame_ms=median=36.5741 p95=43.5404 min=29.9537 max=43.5775
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
gtt_delta_device_bytes=16785408
gtt_delta_resources_bytes=104292352
gtt_delta_end_bytes=109506560
vram_delta_resources_bytes=495616
app_resource_bytes=11372544
vmrss_start_kb=4248
vmrss_end_kb=109816
vmhwm_kb=117920
load_avg_1_end=12.300000
```

### sdl-3.txt

```
backend=sdl_gpu
sdl_version=3.4.16
gpu_driver=vulkan
vulkan_options=api 1.1 + shaderDrawParameters
load_avg_1_start=13.580000
cpu_record_submit_ms=median=0.2037 p95=0.2591 min=0.1012 max=3.9988
frames=300
pipelined_frame_ms_mean=31.169521
isolated_frame_ms=median=30.3397 p95=36.6900 min=30.0612 max=36.8248
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
gtt_delta_device_bytes=16785408
gtt_delta_resources_bytes=104292352
gtt_delta_end_bytes=109506560
vram_delta_resources_bytes=495616
app_resource_bytes=11372544
vmrss_start_kb=4216
vmrss_end_kb=109784
vmhwm_kb=118752
load_avg_1_end=13.190000
```

### sdl-4.txt

```
backend=sdl_gpu
sdl_version=3.4.16
gpu_driver=vulkan
vulkan_options=api 1.1 + shaderDrawParameters
load_avg_1_start=14.060000
cpu_record_submit_ms=median=0.2079 p95=0.2713 min=0.1129 max=3.6427
frames=300
pipelined_frame_ms_mean=30.896529
isolated_frame_ms=median=29.6341 p95=42.7146 min=29.5055 max=43.0671
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
gtt_delta_device_bytes=16785408
gtt_delta_resources_bytes=104292352
gtt_delta_end_bytes=109506560
vram_delta_resources_bytes=446464
app_resource_bytes=11372544
vmrss_start_kb=4260
vmrss_end_kb=109624
vmhwm_kb=118376
load_avg_1_end=13.660000
```

### sdl-5.txt

```
backend=sdl_gpu
sdl_version=3.4.16
gpu_driver=vulkan
vulkan_options=api 1.1 + shaderDrawParameters
load_avg_1_start=13.170000
cpu_record_submit_ms=median=0.2069 p95=0.2628 min=0.0945 max=1.6406
frames=300
pipelined_frame_ms_mean=30.434796
isolated_frame_ms=median=29.6183 p95=36.1898 min=28.3163 max=42.8174
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
gtt_delta_device_bytes=16785408
gtt_delta_resources_bytes=104292352
gtt_delta_end_bytes=109506560
vram_delta_resources_bytes=458752
app_resource_bytes=11372544
vmrss_start_kb=4248
vmrss_end_kb=109772
vmhwm_kb=117708
load_avg_1_end=12.670000
```

### sdl-nooptions-1.txt

```
backend=sdl_gpu
sdl_version=3.4.16
gpu_driver=vulkan
vulkan_options=none
load_avg_1_start=11.930000
cpu_record_submit_ms=median=0.2063 p95=0.2651 min=0.0842 max=5.5622
frames=300
pipelined_frame_ms_mean=28.006527
isolated_frame_ms=median=22.3987 p95=37.9960 min=21.0850 max=38.5307
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
gtt_delta_device_bytes=16785408
gtt_delta_resources_bytes=104292352
gtt_delta_end_bytes=109506560
vram_delta_resources_bytes=430080
app_resource_bytes=11372544
vmrss_start_kb=4220
vmrss_end_kb=109600
vmhwm_kb=117636
load_avg_1_end=12.650000
```

### sdl-nooptions-2.txt

```
backend=sdl_gpu
sdl_version=3.4.16
gpu_driver=vulkan
vulkan_options=none
load_avg_1_start=12.650000
cpu_record_submit_ms=median=0.1958 p95=0.2437 min=0.0917 max=0.2840
frames=300
pipelined_frame_ms_mean=23.361064
isolated_frame_ms=median=22.6304 p95=33.2930 min=18.3518 max=33.5134
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
gtt_delta_device_bytes=16785408
gtt_delta_resources_bytes=104292352
gtt_delta_end_bytes=109506560
vram_delta_resources_bytes=299008
app_resource_bytes=11372544
vmrss_start_kb=4240
vmrss_end_kb=109696
vmhwm_kb=118420
load_avg_1_end=12.360000
```

### vk-1.txt

```
backend=vulkan_raw
vulkan_api=1.3 instance, device 1.3 core (dynamicRendering) + 1.1 shaderDrawParameters
gpu_name=AMD Radeon Graphics (RADV RENOIR)
load_avg_1_start=10.810000
cpu_record_submit_ms=median=0.1637 p95=1.4136 min=0.0711 max=11.4419
gpu_timestamp_frame_ms=median=29.0874 p95=29.1312 min=26.1638 max=29.1570
frames=300
pipelined_frame_ms_mean=31.510187
isolated_frame_ms=median=30.3608 p95=42.9575 min=29.4025 max=42.9936
isolated_gpu_timestamp_ms=median=29.0997 p95=29.1195 min=29.0444 max=29.1988
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
vk_allocations=9
app_resource_bytes=11372544
gtt_delta_device_bytes=8192
gtt_delta_resources_bytes=3432448
gtt_delta_end_bytes=8749056
vram_delta_resources_bytes=21254144
vmrss_start_kb=4536
vmrss_end_kb=107016
vmhwm_kb=115368
load_avg_1_end=11.150000
```

### vk-2.txt

```
backend=vulkan_raw
vulkan_api=1.3 instance, device 1.3 core (dynamicRendering) + 1.1 shaderDrawParameters
gpu_name=AMD Radeon Graphics (RADV RENOIR)
load_avg_1_start=12.300000
cpu_record_submit_ms=median=0.1610 p95=0.2060 min=0.0687 max=3.6697
gpu_timestamp_frame_ms=median=29.0848 p95=29.1328 min=27.5548 max=29.1928
frames=300
pipelined_frame_ms_mean=33.608660
isolated_frame_ms=median=29.5162 p95=37.5130 min=28.8102 max=43.1483
isolated_gpu_timestamp_ms=median=29.0924 p95=29.3769 min=28.4572 max=29.4879
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
vk_allocations=9
app_resource_bytes=11372544
gtt_delta_device_bytes=8192
gtt_delta_resources_bytes=352256
gtt_delta_end_bytes=8749056
vram_delta_resources_bytes=21254144
vmrss_start_kb=4548
vmrss_end_kb=107124
vmhwm_kb=115160
load_avg_1_end=13.580000
```

### vk-3.txt

```
backend=vulkan_raw
vulkan_api=1.3 instance, device 1.3 core (dynamicRendering) + 1.1 shaderDrawParameters
gpu_name=AMD Radeon Graphics (RADV RENOIR)
load_avg_1_start=13.190000
cpu_record_submit_ms=median=0.1561 p95=0.1887 min=0.0772 max=0.2304
gpu_timestamp_frame_ms=median=29.0476 p95=29.1060 min=27.7159 max=29.1713
frames=300
pipelined_frame_ms_mean=29.675249
isolated_frame_ms=median=29.4273 p95=42.3525 min=29.3719 max=42.7703
isolated_gpu_timestamp_ms=median=29.0685 p95=29.0992 min=28.6363 max=29.1028
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
vk_allocations=9
app_resource_bytes=11372544
gtt_delta_device_bytes=8192
gtt_delta_resources_bytes=3432448
gtt_delta_end_bytes=8749056
vram_delta_resources_bytes=21254144
vmrss_start_kb=4516
vmrss_end_kb=107056
vmhwm_kb=115004
load_avg_1_end=14.240000
```

### vk-4.txt

```
backend=vulkan_raw
vulkan_api=1.3 instance, device 1.3 core (dynamicRendering) + 1.1 shaderDrawParameters
gpu_name=AMD Radeon Graphics (RADV RENOIR)
load_avg_1_start=13.660000
cpu_record_submit_ms=median=0.1538 p95=0.1957 min=0.0779 max=0.8861
gpu_timestamp_frame_ms=median=29.0623 p95=29.1072 min=26.2426 max=29.1840
frames=300
pipelined_frame_ms_mean=30.907184
isolated_frame_ms=median=29.4131 p95=42.7457 min=29.1308 max=42.8082
isolated_gpu_timestamp_ms=median=29.0616 p95=29.0993 min=28.7678 max=29.1094
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
vk_allocations=9
app_resource_bytes=11372544
gtt_delta_device_bytes=8192
gtt_delta_resources_bytes=352256
gtt_delta_end_bytes=8749056
vram_delta_resources_bytes=21254144
vmrss_start_kb=4532
vmrss_end_kb=107156
vmhwm_kb=115576
load_avg_1_end=13.170000
```

### vk-5.txt

```
backend=vulkan_raw
vulkan_api=1.3 instance, device 1.3 core (dynamicRendering) + 1.1 shaderDrawParameters
gpu_name=AMD Radeon Graphics (RADV RENOIR)
load_avg_1_start=12.670000
cpu_record_submit_ms=median=0.1545 p95=0.1925 min=0.0744 max=2.6459
gpu_timestamp_frame_ms=median=29.0524 p95=29.1069 min=27.5280 max=29.1339
frames=300
pipelined_frame_ms_mean=29.885322
isolated_frame_ms=median=29.4197 p95=35.9854 min=29.3450 max=36.0068
isolated_gpu_timestamp_ms=median=29.0677 p95=29.1105 min=29.0276 max=29.1108
diff_max_abs_channel=1
diff_mean_abs_channel=0.029614
diff_channels_over_1=0
diff_channels_over_2=0
diff_channels_total=8294400
vk_allocations=9
app_resource_bytes=11372544
gtt_delta_device_bytes=8192
gtt_delta_resources_bytes=3432448
gtt_delta_end_bytes=8749056
vram_delta_resources_bytes=21254144
vmrss_start_kb=4504
vmrss_end_kb=107044
vmhwm_kb=115256
load_avg_1_end=11.930000
```
