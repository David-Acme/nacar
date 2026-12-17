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
steps. The output is `source/255`, blended with `ONE, ONE_MINUS_SRC_ALPHA`, so the unorm store rounds to
the CPU byte when the source bytes are equal.

Border and fill are composed in one step, `source = border + fill*(1 - border.a/255)`, not in the CPU's
two steps. The two differ by at most one rounding per channel.

Shadow instances use integer pixel bounds from `render::shadowReach` (floor/ceil, expanded by one), so
the GPU pixel set equals the CPU bounds.

## Tolerance derivation

The test (`tests/unit/gpu-render-test.cc`, `requireMatchesReference`) allows
`RECORD_TOLERANCE * covering` per channel, where `covering` counts the records whose bounds include the
pixel and `RECORD_TOLERANCE = 2`.

Derivation, under assumption A: every byte stage of the GPU chain differs from the CPU by at most one
unit.

1. One `mul255` stage with inputs that differ by at most one unit differs by at most one unit: for
   `d <= 1`, `floor(x + d) - floor(x)` is at most `ceil(d) = 1`.
2. The border-plus-fill single step adds one rounding: at most one unit per channel.
3. The composite `dst' = src' + mul255(dst', 255 - a')` gives a destination error of at most
   `e_src + (E_prev + e_alpha)`, with `e_src <= 1` and `e_alpha <= 1`. So each overlapping record adds at
   most two units, which gives the bound `2 * covering`.
4. A fully covered solid fill is exact (no rounding stage differs), and the test asserts equality there.

Known gap: assumption A can fail where a gradient colour byte and the coverage byte round differently on
the same pixel. Their product then changes by up to two units, so one record could reach three. No test
scene hits that case and the measured worst is one (below). The auditor must decide whether to add a
scene that does, or to tighten the bound with an exhaustive per-byte check.

## Measurements (lavapipe, debug build, host AMD Ryzen 7 5825U)

- Equivalence: `nacar-test-gpu-render`, 20 test cases, 371 assertions, all pass. Across 41 CPU/GPU
  comparisons the worst channel difference is 1 unit, and no channel exceeds its bound.
- Mutants, each applied in place and restored by sha256 check, each killed by the named test:

| Mutant | File | Killed by (test name pattern) |
| --- | --- | --- |
| M1 swap two corner radii | `src/render/gpu/gpu-renderer.cc` (`radiiOf`) | `per-corner radii*`, `every combination*` |
| M2 drop the clip from the shadow instance | `src/render/gpu/gpu-renderer.cc` (`shadowInstance`) | `a clip cuts every kind*` |
| M3 reverse the batch order | `src/render/gpu/gpu-renderer.cc` (`build`) | `overlapping translucent*` |
| M4 gradient stop off by one | `src/render/gpu/gpu-renderer.cc` (`rectInstance`) | `each gradient kind*`, `gradient stops with translucent*` |
| M5 shadow sample count changed (4 to 3) | `src/gpu/shaders/shadow.slang` | `shadows with zero*` |
| M6 missing premultiply in gradient interpolation | `src/gpu/shaders/rect.slang` | `gradient stops with translucent*` |

- Steady-state allocation: `nacar-test-render-gpu-alloc`, 100 frames of 1000 rects, 50 shadows and an
  8-stop gradient, after 3 warm-up frames: 0 `operator new` calls and 0 SDL allocations.
- Benchmark `nacar-bench-render-gpu`, 10 000 rects, debug build, 300 frames: build P95 9.17 ms, upload
  P95 0.27 ms, build plus upload P95 9.78 ms. A debug build does not measure the budget; see Budget.
- Full debug ctest on the final tree (`624e7d5`, lavapipe, `NACAR_REQUIRE_GPU=1`): 3072 of 3072 pass.
  Skipped: `display-platform-window-smoke` (no display, by design) and `rust-bindings-drift`.
- MinGW under Wine (own prefix, `NACAR_REQUIRE_GPU=1`, lavapipe): `nacar-test-gpu-shader-format` 27
  assertions, `nacar-test-gpu-device` 6172, `nacar-test-gpu-render` 371, `nacar-test-gpu-device-alloc` 7,
  `nacar-test-render-gpu-alloc` 6. All pass. `nacar-test-gpu-device-fault` is not built for MinGW because
  it links with GNU ld `--wrap`.
- Android (`android-x86_64-debug`): the build has no warnings. On `emulator-5580`, `nacar-test-render`
  passes (10670 assertions, 127 test cases). The GPU targets are not built on Android (`src/gpu` is
  built for linux, windows and macos only), so the GPU tests do not run there.

## Shader note

`gradientColour` lives in `rect.slang` inside `#if !defined(NACAR_STAGE_VERTEX)`. DXIL rejects a
vertex-stage reference to the fragment-only `gradientStops` (E30015), so the helper is compiled into the
fragment stage only.

## Budget

Section 22 of the specification allows at most 1 ms P95 on desktop for the UI thread, with zero
allocations per frame. The benchmark measures the CPU build and the upload separately and does not
include the GPU fence wait in `beginFrame`. Lavapipe is a CPU rasteriser, so these numbers bound
the CPU side only and do not predict a desktop GPU.

Release build, lavapipe, four runs of 10 000 rects: build plus upload P95 1.35, 1.00, 4.16 and 1.67 ms
(median about 1.5 ms). Build P95 ranges from 0.64 to 3.82 ms, and upload P95 is about 0.37 ms. The host
was shared and noisy (load average above 20), so the 1 ms budget is not reliably met here. The code is not
optimised yet. The auditor should rerun on a quiet host before deciding.

## Open

- Tolerance: assumption A and the known gap above.
- Depth for opaque records (ADR 0025).
- Masks wait for the scene-text merge (glyph atlas).
- `slangc -profile spirv_1_0` emits warning `E50011 "SPIR-V version too old"` for every shader,
  including a trivial one. It is not suppressed. The output validates with `spirv-val --target-env
  vulkan1.0`.
- DXIL and Metal shaders are compiled but not run here. Windows and macOS were not run.
- Repo-wide `tidy` is not clean at this tree (252 unique findings, mostly `nacar-parameter-struct` in files
  this change does not touch). The files this change adds or edits have no new findings after the
  parameter-struct rewrite.
- Release, ASan and clang-debug full ctests ran before the `rect.slang` guard and the render CMake gate.
  The debug full ctest, the MinGW build and the Wine GPU tests were rerun on the final tree.
