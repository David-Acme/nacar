# 0009. GPU backend: SDL_GPU for drawing, presentation decided separately

Status: Accepted, 2026-12-15 (owner). Evidence: spike S1 (`docs/spikes/s1-render.md`).
Partial presentation and the idle requirement are decided separately (ADR 0026).

## Context

nacar renders its UI on the GPU. Two options were on the table: a nacar-owned
layer over Vulkan, Metal and D3D12 behind a thin interface, or SDL3's SDL_GPU
(3.4.x), which already covers Vulkan, Metal and D3D12 behind one API. The
proposal (sections 11 and 22) requires a desktop UI-thread p95 of at most 1 ms
per frame, zero frames and zero wakeups while idle, and partial presentation.

Spike S1 drew the same instanced scene (10,000 rounded rects with borders and
shadows, 2,000 glyph quads, per-instance clip) on SDL_GPU and on raw Vulkan on
one AMD integrated GPU (RADV, Mesa 26.2.7), offscreen only. Both backends used
the same SPIR-V from one Slang source. Five runs per backend, interleaved:

- CPU time to record and submit a frame was 0.26 ms (SDL_GPU) and 0.20 ms (raw
  Vulkan) at p95 (medians of the five runs), within the 1 ms budget.
- Frame time with two frames in flight was 30.98 ms (SDL_GPU) and 30.91 ms
  (raw Vulkan), with ranges that overlap. Raw Vulkan's GPU timestamp median was
  29.06 ms. Both backends are GPU-bound on this scene, and the cost is in the
  shaders, not in the backend.
- Both backends matched the CPU reference within one 8-bit level.
- The minimal raw Vulkan bench is 604 lines against 341 for SDL_GPU, and its
  binary is 73 KB stripped (dynamic loader) against 2.49 MB for SDL_GPU (static
  SDL, video, GPU and Vulkan subsystems).

Partial presentation is not available through SDL_GPU. SDL_GPU has no damage or
dirty-rectangle API and owns the swapchain. The platform mechanisms are
DXGI `Present1` with dirty rectangles, `VK_KHR_incremental_present`, EGL
`swap_buffers_with_damage` with buffer age, and Wayland `damage_buffer` with
frame callbacks. macOS has none that could be verified. SDL_GPU also exposes no
GPU timestamp query, so GPU cost can only be measured through wall-clock frame
time with SDL_GPU.

## Decision

Accepted by the owner on 2026-12-15:

- nacar draws through SDL_GPU behind a nacar-owned device interface. The
  public API exposes no SDL type. SDL_GPU is the backend that the F0 renderer
  uses on every platform SDL_GPU supports.
- No raw Vulkan backend in F0. The measured frame cost does not favor it, and
  the code is larger. A raw backend can still be added behind the interface
  later if the presentation or profiling work needs it.
- Partial presentation and the idle requirement are not decided here. SDL_GPU
  does not provide them. A separate ADR, with its own spike, must decide
  whether nacar presents through SDL_GPU's swapchain (full frames) or through
  per-platform surface code outside SDL_GPU.
- Shaders follow SDL_GPU's binding and coordinate conventions: vertex storage
  at set 0, vertex uniforms at set 1, fragment samplers and storage at set 2,
  fragment uniforms at set 3, and y-up NDC. Any shader change must keep these.
- Profiling uses wall-clock frame time until a backend exposes timestamps.

## Consequences

- SDL_GPU is one dependency that covers the desktop backends the proposal names.
  Its frame cost matched raw Vulkan on Linux within 1 percent in this
  measurement. Windows and macOS were not measured.
- SDL is a static dependency of about 2.4 MB stripped for this build. That is
  60 percent of the 4 MB hello-world budget in section 22 before nacar code is
  added. A real app also needs windowing and input, so the full cost of SDL
  must be measured in the presentation spike, not here.
- SDL_GPU gives no GPU timestamps, so GPU profiling needs another source (for
  example, RenderDoc or the platform tools) until a timestamp API exists.
- SDL_GPU's SPIR-V binding convention and y-up NDC constrain the shaders. A
  wrong NDC convention mirrors the whole frame without an error; the spike hit
  this and it was found only by comparing with the CPU reference.
- The shader uses `SV_InstanceID`, which needs shaderDrawParameters, and SDL_GPU
  enables that only through its Vulkan options. Both option modes worked on
  RADV. Other drivers were not tested, so whether a strict driver rejects the
  default mode is not known.
- Partial presentation and idle are not solved by this decision. Either outcome
  of the presentation spike adds per-platform code.
- The decision is reversible if the device interface stays the only thing the
  rest of nacar sees. That is a rule to enforce in review. Adding a raw Vulkan,
  D3D12 or Metal backend later would then change one module.
- The GPU frame of about 29 ms on this integrated GPU is above one 60 Hz frame.
  The cause is the shader and scene cost, which is common to both backends.
  Overdraw of shadow quads is the suspect; it was not profiled per pass.

## Sources

- Spike report: `docs/spikes/s1-render.md` in this repository, sections Results
  and Presentation and idle research.
- Microsoft, "DXGI 1.2 presentation improvements" (flip model, dirty rectangles,
  scrolled areas), https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/dxgi-1-2-presentation-improvements
- Microsoft, `DXGI_PRESENT_PARAMETERS`,
  https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/ns-dxgi1_2-dxgi_present_parameters
- Khronos, `VkPresentRegionKHR` (`VK_KHR_incremental_present`),
  https://docs.vulkan.org/refpages/latest/refpages/source/VkPresentRegionKHR.html
- Khronos, `EGL_KHR_swap_buffers_with_damage`,
  https://registry.khronos.org/EGL/extensions/KHR/EGL_KHR_swap_buffers_with_damage.txt
- Khronos, `EGL_EXT_buffer_age`,
  https://registry.khronos.org/EGL/extensions/EXT/EGL_EXT_buffer_age.txt
- Wayland, `wl_surface.damage_buffer` and `wl_surface.frame`,
  https://wayland.app/protocols/wayland (the raw `wayland.xml` was not readable
  when fetched)
- SDL 3.4.20 `SDL_gpu.h` (system header): present modes and absence of
  timestamp and damage APIs. The Conan 3.4.16 header was not compared.
- Apple Metal and `CAMetalLayer` documentation: fetched pages had no body text,
  so the macOS claims are unverified. Third-party reports used instead:
  waterui #2558, Nucleus tao #756, gpui-ce, wgpu #2869, Flutter #138490,
  FLUI #3460.
- nacar architecture proposal v2, sections 11 (render, partial presentation,
  CPU renderer) and 22 (budgets). Appendix C of the proposal lists this
  decision as ADR 0013; this record uses 0009 as the brief set.
