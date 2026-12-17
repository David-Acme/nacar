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
- Mutants, each applied in place and restored by sha256 check. M1 to M7 are each killed by the named test; M8 survives and is equivalent (see its row):

| Mutant | File | Killed by (test name pattern) |
| --- | --- | --- |
| M1 swap two corner radii | `src/render/gpu/gpu-renderer.cc` (`radiiOf`) | `per-corner radii*`, `every combination*` |
| M2 drop the clip from the shadow instance | `src/render/gpu/gpu-renderer.cc` (`shadowInstance`) | `a clip cuts every kind*` |
| M3 reverse the batch order | `src/render/gpu/gpu-renderer.cc` (`build`) | `overlapping translucent*` |
| M4 gradient stop off by one | `src/render/gpu/gpu-renderer.cc` (`rectInstance`) | `each gradient kind*`, `gradient stops with translucent*` |
| M5 shadow sample count changed (4 to 3) | `src/gpu/shaders/shadow.slang` | `shadows with zero*` |
| M6 missing premultiply in gradient interpolation | `src/gpu/shaders/rect.slang` | `gradient stops with translucent*` |
| M7 gradient interpolation scaled by 0.98 | `src/gpu/shaders/rect.slang` (`channelBetween`) | `a gradient across every colour level*` |
| M8 vertex semantic `SV_VertexID` in place of `SV_VulkanVertexID` | `src/gpu/shaders/common.slang` | survives: it builds (spirv-val at `vulkan1.1` accepts it) and all 378 assertions pass. Equivalent, because the device draws with first vertex 0 (`src/gpu/device.cc`) |

- Steady-state allocation: `nacar-test-render-gpu-alloc`, 100 frames of 1000 rects, 50 shadows and an
  8-stop gradient, after 3 warm-up frames: 0 `operator new` calls and 0 SDL allocations.
- Full ctest on the final tree (commit b1e9a68), lavapipe, `NACAR_REQUIRE_GPU=1`, `-j 2`: debug 3197 of 3197 pass,
  release 3175 of 3175, clang-debug 3197 of 3197, ASan 3174 of 3174. Debug and release skip
  `display-platform-window-smoke` and `display-app-loop-window` (no display, by design) and `rust-bindings-drift`
  (bindgen-cli 0.73.2 is not installed here).
- MinGW under Wine (own prefix, `NACAR_REQUIRE_GPU=1`, lavapipe): all five GPU test binaries pass (27, 6172, 378, 7
  and 6 assertions). The MinGW build has no warning; `spirv-val` from the Conan spirv-tools package validates
  `rect.spv` and `shadow.spv` at `vulkan1.1` (exit 0).
- Android (`android-x86_64-debug`): the build has no warnings. On `emulator-5580`, `nacar-test-render` passes
  (10670 assertions, 127 test cases). The GPU targets are not built on Android.

## Performance

The bench is `nacar-bench-render-gpu`, with two modes.

- `instructions` (target `nacar-bench-render-gpu-build`) runs `buildInstances` (validation and the instance build) over
  the 10 000-rect scene for 300 frames. It creates no device and no lavapipe. Its whole-process cachegrind count is
  the budget `render-gpu-instructions`, margin 0.1 %.
- `build-upload` (target `nacar-bench-render-gpu`) runs the same build and the device upload. Its CPU wall clock is the
  budget `render-gpu-build-upload-wall` (metric `render-gpu-10k-cpu-build-upload-p50-ns`). It refuses to run without
  `VK_DRIVER_FILES`, and its instruction count is not gated.

### Instructions (ADR 0033 gate, Valgrind cachegrind, cache simulation off, release build)

| Run | Instructions |
| --- | --- |
| 1 | 951 144 475 |
| 2 | 951 144 475 |
| 3 | 951 144 475 |

Three identical runs, spread 0. Under the gate's environment (`PATH`, `LC_ALL=C`, `VK_DRIVER_FILES` forwarded) the
same three runs give 951 144 518 each, and the head-against-head gate run passes with that count.

Per rect, over 300 frames of 10 000 rects (3 000 000 rect builds): `buildInstances` self is 507 388 688, which is
169.1 per rect. `validateRoundedRect` is 438 000 000 for 6 000 000 calls, which is 73 per call and 146 per rect (two
rounded shapes per rect). The total is 315.1 per rect, and the rest is process start-up.

### Validation and build: attempts (before 438 000 000 validation, 507 388 688 build)

| Attempt | Validation | Build | Kept |
| --- | --- | --- | --- |
| Branch-only validity predicate, original body as the error path | 432 000 000 (-0.6 %, -6 M) | unchanged | no: it adds a second predicate and an error path for 0.6 % |
| Error string built in a helper (`failAt`) | 438 000 000 | unchanged | no: the compiler inlined the helper back |
| Rect instance filled in place by `emplace_back` | unchanged | 546 388 420 (+39 M) | no: zeroing and assignment cost more than the copy saved |

No attempt is kept. The 14 float predicates of `validateRoundedRect` cost about 70 instructions per call and are
already near their floor. The remaining cost is the stack canary and frame that the error path's `std::string`
forces on the valid path, about 9 instructions per call. Removing it needs an out-of-line error path, and the repo
has no portable no-inline mechanism. Skipping validation for records that did not change is not exact-safe: the
`DisplayList` has no revision counter, and comparing contents costs as much as validating. It is not implemented.

### Device mode (not gated: lavapipe and device work vary between runs)

Three runs of `build-upload` under cachegrind, on a shared host: 1 314 238 675, 1 313 241 077 and 1 314 752 504
(spread 0.115 %). Earlier runs on the same host gave 1 315 173 020, 1 313 653 419 and 1 313 711 391 (0.116 %), and on
a quieter run 1 314 064 270, 1 314 042 007 and 1 314 070 258 (0.002 %). The spread is above the 0.1 % margin, so the
device mode cannot be gated on instructions. Lavapipe's thread count does not remove it: with `LP_NUM_THREADS=0`
three runs spread 0.136 % and unset spread 0.081 % on the same load. The residual outside `buildInstances` is about
368 million instructions of device and lavapipe work.

### Wall clock (release build, `render-gpu-build-upload-wall`)

- Build plus upload p50 over 300 frames: 774 179 ns in the final run (`render-gpu-10k-cpu-build-upload-p50-ns`). Earlier
  runs, in milliseconds: 0.766, 0.765 and 0.812, on a host with load average 11 to 14.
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
6. The final-tree counts are in Measurements and Performance above: all full ctests pass with the counts given,
   and the MinGW build and the five Wine GPU tests pass.
