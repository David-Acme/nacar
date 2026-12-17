# 0026. Damage tracking and partial presentation

Status: Accepted, 2026-12-15 (owner). Draft from proposal §2.2, §11.3, §22 and §28, and from spike S1 (`docs/spikes/s1-render.md`). Numbering: proposal Appendix C calls this topic 0015; this repository numbers it 0026 in writing order.

Part of this topic is already left open by ADR [0009](0009-gpu-backend.md), which says: "Partial presentation and the idle requirement are not decided here. SDL_GPU does not provide them. A separate ADR, with its own spike, must decide whether nacar presents through SDL_GPU's swapchain (full frames) or through per-platform surface code outside SDL_GPU." This ADR is that separate ADR. It decides what it can and leaves the presentation route open, as Open says.

## Context

Proposal §11.3 sets the goal "repintar solo lo que cambia" (redraw only what changes). It gives a table of mechanisms per platform:

- Windows: `Present1` with dirty rectangles.
- Vulkan: `VK_KHR_incremental_present`.
- Android and Linux: `EGL_KHR_swap_buffers_with_damage`, with buffer age read on every frame.
- Wayland: `wl_surface.damage_buffer`.
- macOS and iOS: no present-with-damage. Only the render can be limited, with a scissor, so the saving is in pixels drawn.

Proposal §11.3 also says "si el daño supera un umbral (medido en S1), se redibuja todo": if the damage exceeds a threshold measured in S1, redraw everything. S1 did not measure a threshold. S1's own list of unmeasured items includes presentation, vsync, partial presentation and idle power, because the spike is headless (S1 Not measured).

Proposal §22 sets the desktop idle budget at 0 frames and 0 wakeups in 10 minutes. §2.2 law 1 says the same. §11.3 says a blinking cursor redraws its own rectangle.

S1 research, which was not measured (S1 Presentation and idle research):

- The DXGI row says the app must rewrite every pixel inside each dirty rectangle and no pixel outside. Scroll rectangles are not supported with DISCARD or SEQUENTIAL. Dirty rectangles are not supported on multisampled swapchains.
- The Vulkan row does not say whether the rectangles are a hint. S1 marks that point unverified.
- The EGL row says the rectangles are a hint, and that buffer age 0 means the contents are undefined.
- The Apple rows were not readable. S1 says the macOS claims come from third-party reports and are unverified.
- Wayland frame callbacks are requested only while the app animates. Windows presents only when something is dirty.

S1 measured CPU recording and submission at about 0.26 ms per frame, at p95 (ADR 0009, Context). The GPU frame of about 29 to 31 ms was the cost on the measured integrated GPU, for both backends. A saving from damage could matter on this hardware, but no saving was measured.

Constraint from §28, decision 3: "Gana la capa propia si es la única forma de tener presentación parcial y control del ritmo de frames" (the own GPU layer wins if it is the only way to get partial presentation and frame pacing). ADR 0009 presents per-platform surface code outside SDL_GPU as a route that is not the own GPU layer. Whether that route counts as "the only way" is for the owner to decide.

## Decision

1. Damage. Each frame records the rectangles that changed, from the scene. Only those rectangles are rendered (§11.3).
2. Presentation where supported. Where the platform offers partial presentation (§11.3 table), only damaged rectangles are presented.
3. Presentation where not supported. On macOS and iOS, damage limits the render with a scissor, and the saving is in pixels drawn (§11.3). This row is unverified (S1, Apple rows).
4. Full redraw. When the damage passes a threshold, the whole frame is redrawn (§11.3). The owner accepted this approach on 2026-12-15. The threshold is not set and is measured later. See Open.
5. Buffer age. On EGL, the buffer age is read on every frame. The damage that must be redrawn depends on it (§11.3, S1 EGL row).
6. Idle. With nothing to change, nacar makes no frame and no wakeup (§2.2, §22). A changing element damages only its own rectangle, as the blinking cursor example in §11.3 does.
7. Pacing. An animation sets its own `maxFps`. The platform receives frame-rate hints (§11.3: `CADisplayLink.preferredFrameRateRange` and `Surface.setFrameRate`).

## Consequences

- Partial presentation needs platform code. ADR 0009 says each route adds per-platform code.
- The damage system needs a test of the rectangles it records. The repository has no such code yet.
- The idle requirement needs a long run on a display. S1 did not run one.
- The primitives of ADR [0025](0025-render-primitives.md) are the same whichever presentation route is chosen.

## Open

- Presentation route. Full frames through SDL_GPU's swapchain, or per-platform surface code outside SDL_GPU (ADR 0009, Decision). A presentation spike on a display is needed before the route is chosen. The spike was not run.
- Threshold. §11.3 says the threshold was measured in S1. S1 did not measure it. The value must come from a measurement on a display.
- The §28 decision 3 reading. Whether per-platform surface code is "the only way" to partial presentation, which would decide in favour of the own GPU layer.
- Apple. No present-with-damage API was found, and the Apple pages were not readable (S1). Verify before relying on the row.
- Vulkan rectangles. Whether `VK_KHR_incremental_present` rectangles are a hint or a rule (S1 unverified).
- Scroll rectangles. DXGI supports them with some swap modes. The proposal does not say whether nacar uses them for lists (§22 sets a 10,000-row scroll budget).
- Idle wait. The blocking waits for Windows, Vulkan and SDL_GPU were not checked (S1, Presentation and idle research).
- Frame-rate hints. The proposal names the APIs and gives no values for `maxFps`.

## Sources

- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §2.2 (law 1), §11.3, §22, §28 (decision 3).
- ADR [0009](0009-gpu-backend.md), Context and Decision.
- ADR [0025](0025-render-primitives.md), for the no-multisampling rule.
- Spike S1: `docs/spikes/s1-render.md`, sections Results, Presentation and idle research, Not measured, Recommendation.
- Platform references cited by S1: Microsoft DXGI 1.2 presentation improvements; Khronos `EGL_KHR_swap_buffers_with_damage` and `EGL_EXT_buffer_age`; Khronos `VkPresentRegionKHR`; Wayland `wl_surface.damage_buffer` (as listed in S1).
