# 0040. GPU renderer: batching, equivalence tolerance and budget

Status: Proposed, 2026-12-17 (implementer; the auditor decides).

## Context

`render::DisplayList` is painted by the CPU renderer (`src/render/paint.cc`, see
`docs/reference/render/cpu-renderer.md`). ADR 0025 chose instanced primitives with the clip in every
instance and analytic anti-aliasing; ADR 0009 fixes the SDL_GPU device and the binding convention. The
GPU backend draws the same display list through `gpu::Device`, so its output must match the CPU
renderer pixel by pixel within a bound that is derived here, not chosen to pass.

## Decision

### Painter's order and batching

- `src/render/gpu/gpu-renderer.cc` walks `DisplayList::order` once. Consecutive records of one kind
  (rect or shadow) form one run, and each run is one instanced draw (`gpu::DrawBatch`).
- One render pass per frame (`gpu::Device::drawPass`). Each batch pushes a `View` uniform with
  `batch.x = first`, so the shader index is `batch.x + SV_InstanceID`.
- One upload per instance buffer per frame. The instance vectors keep their capacity, so a steady
  frame allocates nothing (measured below).
- Masks are not drawn. `Renderer::paint` returns `render-gpu.mask-unsupported` for a list that
  contains one; the backend never skips a mask silently.

### Depth

No depth buffer. Order comes from draw order, as the CPU renderer does. The ADR 0025 question of opaque
front-to-back depth is left open: it needs a measured case where overdraw is the cost, and none is
measured yet.

### Exact byte arithmetic

The shader mirrors the CPU byte arithmetic in float: `mul255(a,b) = floor((a*b + 127.5)/255)`,
`levelOf(u) = floor(255*saturate(u) + 0.5)`, premultiplication and coverage scaling use the same
steps. For integer operands the CPU `(a*b + 127)/255` and the GPU `floor((a*b + 127.5)/255)` are equal,
because `a*b + 127.5` is never a multiple of 255. The output is `source/255`, blended with
`ONE, ONE_MINUS_SRC_ALPHA`, so the unorm store rounds to the CPU byte when the source bytes are equal.

Border and fill are composed in one step, `source = border + fill*(1 - border.a/255)`, not in the CPU's
two steps. The two differ by at most one rounding per channel.

Shadow instances use integer pixel bounds from `render::shadowReach` (floor/ceil, expanded by one), so
the GPU pixel set equals the CPU bounds.

### Shader target

The SPIR-V target is `spirv_1_3` and validates with `spirv-val --target-env vulkan1.1`. The device requests
Vulkan 1.1. ADR 0037 (amendment of 2026-12-17) records the reasons and the exclusions.

## Tolerance derivation

The test (`tests/unit/gpu-render-test.cc`, `requireMatchesReferenceOn`) allows each pixel the sum, over the
records that cover it, of a per-record bound from `toleranceOf`:

| Record | Bound per record |
| --- | --- |
| rect, solid fill, no border | 2 |
| rect, gradient fill, no border | 4 |
| rect with a border, solid fill | 5 |
| rect with a border, gradient fill | 7 |
| shadow | 2 |

The previous bound, `2 * covering`, was not derived correctly for gradients or for borders. The step
that said a `mul255` of two bytes that each differ by one differs by at most one is false, and this
derivation replaces it.

### Error model

- P1 (coverage). The outer coverage byte `O`, the clip byte `K`, and the shadow byte each differ from the CPU
  byte by at most one. The GPU computes the coverage in float and the CPU in double; each is one rounding
  of nearly equal real values.
- P2 (gradient colour). Each gradient colour byte differs by at most one per channel. The GPU interpolates
  the position in float, and the level error is 255 times the position error divided by the stop
  separation. P2 is a precondition, not a proof for every input. Open item 1 states when it can fail.
- Solid colours are exact.

### Derivation of the fill record

Let `S = mul255(O, K)` and `S' = mul255(O', K')`, with `|O' - O| <= 1` and `|K' - K| <= 1`. The product of
two bytes that each move by one moves by at most 2 units of 255, so `|S' - S| <= 2`. For a fill with
colour `c`, alpha `a`, and destination `D`, the output is `mul255(c, S) + mul255(D, 255 - mul255(a, S))`.
The colour term and the destination term are independent, so the worst error for one record is the
maximum over `S` of the largest `|u + v|`, where `u` is the colour-term error and `v` the destination-term
error. An exhaustive enumeration over the 1242 reachable `(S, S' - S)` pairs, all colour values, all alpha
values, all destination values, and the errors `-1, 0, 1` on colour and alpha, gives:

- solid fill: worst 2;
- gradient fill (colour and alpha each off by one): worst 4.

The enumeration is a scratch program in the build directory and is not committed. The bound 4 includes the
case where the gradient colour and the shape byte both round the same way on one pixel, which was the open
gap of the previous version of this ADR.

### Derivation of a bordered record

The border layer is `mul255(border, R)`, with `R = mul255(ring, K)`. Its errors behave like the fill's
shape errors, so the layer alone is bounded by 2 (the solid enumeration, with the border colour exact).
The fill's error passes through the border's factor `(1 - border.a/255)`, which is at most one, so it adds at
most the fill bound. The CPU composes in two roundings and the GPU in one fractional step; the difference is at
most one unit. Summed per stage: solid fill with border `2 + 2 + 1 = 5`; gradient fill with border
`2 + 4 + 1 = 7`. These are sums of per-stage worst cases. They are valid upper bounds and not tight.

### Sharpness

A solid, fully covered, unclipped pixel has no coverage error, so its error is 0. Interior pixels of a
gradient have error at most 1 per colour channel plus the destination term. The bounds above cover edge pixels,
which carry the coverage errors.

## Measurements (lavapipe, host AMD Ryzen 7 5825U)

- Equivalence: `nacar-test-gpu-render`, 21 test cases, 378 assertions, all pass on the final debug tree.
  The new case `a gradient across every colour level under anti-aliased edges stays within the derived
  bound` draws eight rows of a 256-pixel black-to-white opaque gradient at fractional top, bottom and left
  edges (partial coverage at several levels). Its measured worst channel difference is 0, against the derived
  bound 4 for each gradient record.
- Mutants, each applied in place and restored by sha256 check, each killed by the named test:

| Mutant | File | Killed by (test name pattern) |
| --- | --- | --- |
| M1 swap two corner radii | `src/render/gpu/gpu-renderer.cc` (`radiiOf`) | `per-corner radii*`, `every combination*` |
| M2 drop the clip from the shadow instance | `src/render/gpu/gpu-renderer.cc` (`shadowInstance`) | `a clip cuts every kind*` |
| M3 reverse the batch order | `src/render/gpu/gpu-renderer.cc` (`build`) | `overlapping translucent*` |
| M4 gradient stop off by one | `src/render/gpu/gpu-renderer.cc` (`rectInstance`) | `each gradient kind*`, `gradient stops with translucent*` |
| M5 shadow sample count changed (4 to 3) | `src/gpu/shaders/shadow.slang` | `shadows with zero*` |
| M6 missing premultiply in gradient interpolation | `src/gpu/shaders/rect.slang` | `gradient stops with translucent*` |
| M7 gradient interpolation scaled by 0.98 | `src/gpu/shaders/rect.slang` (`channelBetween`) | `a gradient across every colour level*` |
| M8 vertex semantic `SV_VertexID` in place of `SV_VulkanVertexID` | `src/gpu/shaders/common.slang` | see the device doc, mutant row M8 |

- Steady-state allocation: `nacar-test-render-gpu-alloc`, 100 frames of 1000 rects, 50 shadows and an
  8-stop gradient, after 3 warm-up frames: 0 `operator new` calls and 0 SDL allocations.
- Full debug ctest on the final tree, lavapipe, `NACAR_REQUIRE_GPU=1`: 3072 of 3072 pass. Skipped:
  `display-platform-window-smoke` (no display, by design) and `rust-bindings-drift`.
- MinGW under Wine (own prefix, `NACAR_REQUIRE_GPU=1`, lavapipe): all five GPU test binaries pass.
- Android (`android-x86_64-debug`): the build has no warnings. On `emulator-5580`, `nacar-test-render` passes
  (10670 assertions, 127 test cases). The GPU targets are not built on Android.

## Performance

The bench is `nacar-bench-render-gpu`. Its `build-upload` argument, which the perf gate passes, runs
300 frames of `Renderer::build` and `Device::upload` on 10 000 rects, with no paint. It pins lavapipe to a
single thread (`LP_NUM_THREADS=0`), disables the Mesa shader disk cache (`MESA_SHADER_CACHE_DISABLE=true`), and,
when `VK_DRIVER_FILES` is not set, points it at the first `lvp_icd*` file in `/usr/share/vulkan/icd.d`.

### Instructions (ADR 0033 gate, Valgrind 3.25.1 cachegrind, cache simulation off, release build)

| Run | Instructions |
| --- | --- |
| 1 | 1 432 972 150 |
| 2 | 1 433 145 908 |
| 3 | 1 432 817 014 |

The spread is 328 894, which is 0.023 % of the total. The budget `render-gpu-instructions` has a margin of
0.1 %.

The Mesa shader disk cache changed the count by about 9 % when it was warm (1 173 157 136 on a warm cache,
against 1 432 972 150 cold). That is why the bench disables it. The first measurement with the cache enabled
varied between runs, and the variance came from that cache.

Per rect: `Renderer::build` is 507 410 265 self instructions and `validateRoundedRect` is 438 000 000, which
is 945 410 265 over 300 frames of 10 000 rects, or 315 instructions per rect. Of that, 169 are `build` and 146
are the validation of the two rounded shapes each rect carries. The rest of the total is lavapipe pipeline
compilation and device setup (416 087 967 instructions in unnamed code).

Candidate wins not kept: validation is the contract that rejects NaN and negative sizes, and it cannot be
skipped or merged without changing its error reporting. Reserving or in-place construction of the instance
vectors changes no steady-state count, because the vectors keep their capacity. No variant was measured
beyond the profile above.

### Wall clock (release build, `render-gpu-build-upload-wall`)

- Build plus upload p50 over 300 frames, three runs: 0.766, 0.765 and 0.812 ms, on a host with load average
  11 to 14.
- Debug build, lavapipe, earlier measurement: build P95 9.17 ms, upload P95 0.27 ms, build plus upload P95 9.78 ms.

Section 22 of the specification allows at most 1 ms P95 on desktop for the UI thread, with zero allocations per
frame. The benchmark measures the CPU build and the upload separately and does not include the GPU fence wait in
`beginFrame`. Lavapipe is a CPU rasteriser, so these numbers bound the CPU side only and do not predict a
desktop GPU.

## Shader note

`gradientColour` lives in `rect.slang` inside `#if !defined(NACAR_STAGE_VERTEX)`. DXIL rejects a
vertex-stage reference to the fragment-only `gradientStops` (E30015), so the helper is compiled into the
fragment stage only.

## Open

1. Gradient precondition P2. Validation does not reject a gradient whose stop separation or coordinate range
   breaks P2. The position error grows with the coordinate magnitude and shrinks with the gradient length; the
   colour error grows with the inverse of the stop separation. A scene with stops closer than about 2^-10 of
   the gradient length, or a very short gradient far from the origin, can exceed the per-record bound. The
   auditor must decide whether validation should reject such gradients, or accept the bound as conditional.
2. Depth for opaque records (ADR 0025).
3. Masks wait for the scene-text merge (glyph atlas).
4. DXIL and Metal shaders are compiled but not run here. Windows and macOS were not run.
5. Repo-wide `tidy` is not clean at this tree (252 unique findings, mostly `nacar-parameter-struct` in files this
   change does not touch). The files this change adds or edits have no new findings.
6. The release, ASan and clang-debug full ctests were rerun on the final tree; see the commit message of the
   final commit for the counts.
