# 0025. Instanced render primitives, per-instance clip and analytic antialiasing

Status: Proposed, 2026-12-15. Draft from proposal §2.1, §11.1, §11.2, §12 and §17.4, and from spike S1 (`docs/spikes/s1-render.md`). The owner accepts or changes it. Numbering: proposal Appendix C calls this topic 0014; this repository numbers it 0025 in writing order. [0009](0009-gpu-backend.md) decides the GPU backend and nothing about the primitives. This ADR does not restate it.

## Context

Proposal §11.1 names five kinds of primitive, each drawn with one instanced call: `rect`, `shadow`, `mask`, `image` and `path`. Proposal §11.2 sets five rules for the renderer. §2.1 chooses primitives with damage over an immediate-mode canvas, because a canvas breaks the energy budget. The proposal cites a public benchmark: one draw call for many rects cost 0.004 ms of CPU, against 3.651 ms with one call per rect (§11.1). That figure is the proposal's citation. Nothing in this repository measured it.

ADR [0009](0009-gpu-backend.md) draws through SDL_GPU behind a nacar-owned device interface. The primitives sit above that interface.

Spike S1 drew three kinds: shadows, rounded rects and glyph quads. Its evidence is in these places:

- One instanced draw per kind. The archive branch `archive/spike-s1-render` has `spikes/s1-render/src/bench-sdlgpu.cc`, which calls `SDL_DrawGPUPrimitives(pass, 6, count, 0, 0)` once for shadows, once for rects and once for glyphs (lines 256 to 271).
- Instance records of 8 float4, or 128 bytes (S1 Method, Scene).
- A per-instance clip on every kind. The clip is an axis-aligned rectangle, and the fragment shader discards pixels outside it (archive branch `archive/spike-s1-render`, file `spikes/s1-render/shaders/primitives.slang`, function `outsideClip`).
- Analytic antialiasing for rects. The rect fragment shader computes a signed distance to a rounded box and returns `saturate(0.5 - d)`, a one-pixel coverage ramp (same archive file, `fsRect`).
- Shadows use a closed-form error-function blur, applied on both axes (`fsShadow`, S1 Judgment calls). Proposal §11.1 describes a different method: an exact value on one axis and about four samples on the other.
- Correctness against a CPU reference within one 8-bit level, on both backends (S1 Correctness).

Two S1 facts constrain this ADR. S1 says that `Present1` with dirty rectangles is "Not supported on multisampled swap chains" (S1 Presentation table, DXGI row). Proposal §11.2 rule 1 relies on the same fact.

Not measured in S1: image, path and gradient fills; rounded clips; depth-ordered passes; persistently mapped ring buffers; pipeline caches; Metal output (S1 Not measured).

Alternatives the proposal discusses: an immediate-mode canvas (rejected in §2.1 for energy); one draw call per rect (rejected in §11.1, the cited benchmark); MSAA (rejected in §11.2 rule 1, because of `Present1`); and a clip that breaks batching, as in Qt (rejected in §11.2 rule 2).

## Decision

1. Kinds. The renderer has five primitive kinds: `rect`, `shadow`, `mask`, `image` and `path` (§11.1). Each kind is drawn with one instanced call per pass.
2. Rect. A rounded box with a corner radius per corner. The fill is a colour, or a linear, radial or conic gradient. The border is a second colour (§11.1). S1 tested the solid fill and the border, with a radius per corner. It did not test gradients.
3. Shadow. The shadow uses the analytic blur method that §11.1 describes, at constant cost for any radius and with no offscreen pass. S1 did not test that method (see Open).
4. Mask. Glyphs and icons come from one alpha-only atlas and are coloured in the shader (§11.1, §12). ADR [0027](0027-icons-svg-to-atlas.md) covers icons.
5. Image. Textures are drawn with `fit`, `fill` or `cover`, and with nine-slice. External video textures use the same kind (§11.1, §17.4).
6. Path. Paths are tessellated before they reach the renderer. User `Shader` nodes are compiled when the app is built (§11.1).
7. Clip. Every kind carries its clip in its instance data, including glyphs and icons (§11.2 rule 2). The clip is rounded in the proposal. S1 tested only an axis-aligned clip.
8. Antialiasing. Antialiasing is analytic, through a signed distance function. No multisampling (§11.2 rule 1).
9. Order. Opaque primitives draw front to back with a depth test. Translucent primitives draw back to front (§11.2 rule 3).
10. Shaders. A fixed shader set is compiled at build time from Slang to SPIR-V and to MSL. Nothing is compiled while the app runs (§11.2 rule 4).
11. Buffers and caches. Instance data sits in a persistently mapped ring buffer. Compiled pipelines are cached on disk (§11.2 rule 5).

## Consequences

- A new kind needs one shader pair and one pipeline. The number of draw calls per frame is bounded by the number of kinds, which is five.
- Clip in the instance data keeps batching. Glyphs do not escape a rounded clip, which the proposal names as a known failure of other renderers (§11.2 rule 2).
- Analytic antialiasing rules out multisampling. Partial presentation through `Present1` stays possible (ADR [0026](0026-damage-and-partial-presentation.md)).
- The S1 result covers three kinds. The costs of `image` and `path`, and of gradients, are unknown.
- The 128-byte instance record of S1 is a spike figure. No budget for the record is set.

## Open

- Rounded clip. The proposal requires it. S1 tested only an axis-aligned clip. A test is needed before the clip test is written.
- Shadow method. §11.1 describes one exact axis and about four samples on the other. S1 used an exact separable blur on both axes. The two methods differ in cost and in accuracy. Measure the proposal's method before accepting §11.1.
- Ordering. Rule 3 needs a depth buffer and two passes. S1 used premultiplied blending in one pass with no depth, and the proposal's ordering has not been tested.
- Gradients. The proposal lists three kinds of gradient. The first release may need fewer.
- Image details. 9-slice rules, texture formats and the external video path are not specified.
- Path tessellation. The proposal does not name the tessellator.
- Instance size and ring size. S1 used 128 bytes per instance. No target is set.
- MSL output. The Metal shader output of S1 was generated and not validated (S1 Not measured).

## Sources

- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §2.1, §11.1, §11.2, §11.4, §12, §17.4.
- ADR [0009](0009-gpu-backend.md), Decision.
- Spike S1: `docs/spikes/s1-render.md`, sections Method (Scene, Shader, Backends), Correctness, Presentation and idle research, Not measured, Judgment calls.
- Archive branch `archive/spike-s1-render`, read with `git show`: `spikes/s1-render/shaders/primitives.slang` and `spikes/s1-render/src/bench-sdlgpu.cc` (lines 256 to 271).
