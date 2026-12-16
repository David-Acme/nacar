# nacar::render CPU renderer

Module `render` (layer 2) in `src/render/`. Its headers are private and sit next to the `.cc` files: `display-list.hxx`, `paint.hxx`, `render-errors.hxx`, `validate.hxx`, `blend.hxx`, `shape.hxx`, `shadow.hxx`, `gradient.hxx` and `deterministic-math.hxx`. The module depends on `nacar::base-error` only. It has no GPU API and no third-party rasterizer.

The CPU renderer is the reference for exact, headless golden tests. A GPU backend is not decided, so it has no public API yet.

## Display list

`nacar::render::DisplayList` is plain data. Each primitive is a record in one of three arrays, and `order` lists references to them. Painting follows `order` front to back of the list: a later entry is drawn over an earlier one (painter's order). The opaque front-to-back depth pass is a GPU optimization and is not modelled.

- `rects`: a rounded box with a radius per corner (`RoundedRect`), a `Fill` and an optional border (`borderWidth`, `borderColor`). A fill is a solid `Color` or a `Gradient` (linear, radial or conic) over at least two `GradientStop`s.
- `shadows`: a rounded-rect shadow with `offset`, `blur`, `spread` and `color`.
- `masks`: an A8 coverage bitmap with a `stride`, placed at `x`, `y` and coloured by `color`.
- Every record carries a mandatory `clip`, a rounded rect with a radius per corner. It applies to every kind, masks included. A default-constructed clip has a zero box and clips everything.

`image` and `path` are out of scope and are not stubbed.

## Colour and blending

Colours enter as straight-alpha sRGB `Color` (RGBA8). The target is an RGBA8 premultiplied buffer that the caller owns, described by `Target{width, height, stride, pixels}`.

Blending happens in sRGB-encoded space, with no linearization. Skia's raster pipeline also blends this way. Its note on the raster tragedy explains the linear-light alternative and how it changes edges and text (https://skia.org/docs/dev/design/raster_tragedy/). We keep encoded space so the output matches what existing toolkits produce.

Integer arithmetic only:

- `mul255(a, b) = (a*b + 127) / 255`. For 0 ≤ a, b ≤ 255 this is the exact round-half-up of `a*b/255`.
- Premultiply: each channel is `mul255(channel, alpha)`.
- Over (`composeOver`): `dst = src + mul255(dst, 255 - src.alpha)`. Because the source is premultiplied (`src.channel ≤ src.alpha`), the sum never exceeds 255, so there is no overflow.
- Coverage scales a premultiplied source with `mul255` per channel.

Gradients interpolate premultiplied colours. A colour with zero alpha then contributes no colour, which avoids dark fringes at transparent stops. Each channel is rounded with `floor(x + 0.5)` and clamped to [0, 255].

## Anti-aliasing

Coverage is analytic. For each pixel centre, `roundedRectCoverage` computes the signed distance to the rounded box (Inigo Quilez's rounded-box SDF, with the radius chosen per quadrant), and coverage is `clamp(0.5 - sdf, 0, 1)`. There is no supersampling and no multisampling.

The border is the ring between the outer shape and the inset shape (`insetRoundedRect`, radii reduced by the border width), and it is composed over the fill.

## Shadows

`shadowCoverage` follows Evan Wallace's analytic rounded-rect shadow (CC0, https://madebyevan.com/shaders/fast-rounded-rectangle-shadows/). The integral across x is closed-form, computed from `erf`. Across y the integral is approximated with four Gaussian samples, clamped to ±3σ and to the box's extent. σ is `blur / 2`, with a minimum of 0.001.

Spread expands the half-size of the box, and the corner radius becomes `clamp(radius + spread, 0, min(halfWidth, halfHeight))`. The shadow's bounds extend `2·blur + 2` pixels around the offset box. The Gaussian is cut at 3σ = 1.5·blur, so this margin covers the whole non-zero region.

## Determinism

Golden tests must be bit-exact on GCC, Clang, MinGW under Wine and Android x86_64.

- `nacar_render` is compiled with `-ffp-contract=off`, unless the compiler is MSVC. GCC's default may fuse `a*b + c` into an FMA on targets that have one (https://gcc.gnu.org/onlinedocs/gcc/Optimize-Options.html). A fused operation rounds once, not twice, so results would differ between targets. The flag makes the rounding identical on every target.
- The module uses only IEEE 754 operations: `+ - * /`, `sqrt`, `floor`, `ceil` and `fabs`. Those are exact or correctly rounded by the standard, so C libraries cannot disagree about them.
- `erf`, `exp` and `atan2` are not taken from libm. They are implemented in `deterministic-math.cc`:
  - `erfApproximation`: the Numerical Recipes Chebyshev fit of erfc (its stated fractional error is below 1.2e-7). It returns exactly ±1 once the exponent exceeds `EXP_CUTOFF` = 60, which happens for |x| above about 7.7. Measured maximum absolute error against `std::erf` on [-6, 6] is 8.3e-8, at x ≈ -0.040. For x ≥ 2 the error is below 1e-10. At the origin the fit returns -3.0e-8 instead of 0. For every other x, `erf(-x)` is exactly `-erf(x)`, because both come from the same erfc value.
  - `expNegative`: a Taylor series of order 6 for exp(-u), with u = t / 1024, then 10 squarings. It is checked against `std::exp` to relative 1e-9.
  - `atan2Deterministic`: a 12-term series for atan on |w| ≤ tan(π/8), with the reduction atan(z) = π/4 + atan((z-1)/(z+1)) for larger z. It is checked against `std::atan2` to 1e-9 on a grid, and exactly on the axes.
- The `std::` references above exist only in unit tests, on the host. They are not used when rendering.

## Damage

`paint` takes a list of damage rectangles in pixels. For each damage rectangle, in order, it visits the primitives in list order and paints each pixel inside both the rectangle and the primitive's bounds. A pixel that lies inside an earlier damage rectangle is skipped, so overlapping damage blends each pixel once. Pixels outside every damage rectangle are never written, which is why they stay byte-identical. An empty damage list paints nothing.

Damage rectangles are clipped to the target. A damage rectangle with zero width or height is accepted and paints nothing.

## Allocation

Painting a display list into a target allocates nothing, on the first paint and on every later paint. `tests/alloc/` builds `nacar-test-allocation-counter`, a static library that replaces the global `operator new` and `operator delete` (all sized, aligned and nothrow forms) and counts allocations with a relaxed atomic. Only the `render-alloc` test executable links it. The test also checks that the counter counts something, so a zero result cannot come from a counter that was never linked.

`tests/alloc/.clang-tidy` turns off `cppcoreguidelines-no-malloc` and `cppcoreguidelines-owning-memory` for that folder only, because the replaced `operator new` has to call `malloc` and `free`.

## Validation and errors

Every public entry point validates its input and returns `nacar::Result<void>`. Errors come from the `nacar::render_errors` catalogue, and a rejected list leaves the target untouched.

| Code | Condition |
| --- | --- |
| `render.invalid-target` | The stride cannot hold a row of RGBA pixels, or the buffer cannot hold every row. |
| `render.invalid-reference` | An `order` entry refers to a record or gradient stop that does not exist. |
| `render.invalid-mask` | A mask's stride is smaller than its width, or its alpha buffer cannot hold every row. |
| `render.invalid-gradient` | A linear gradient has coincident start and end points, or a radial gradient has a radius that is not positive. |
| `render.non-finite` | A coordinate, size, radius, width, offset or angle is NaN or infinite. |
| `render.negative-size` | A width or height is negative. |
| `render.negative-radius` | A corner radius is negative. |
| `render.radius-too-large` | A corner radius is larger than half of the shorter side. |
| `render.negative-border` | A border width is negative. |
| `render.negative-blur` | A shadow blur is negative. |
| `render.too-few-stops` | A gradient has fewer than two stops. |
| `render.stop-out-of-range` | A stop offset is outside [0, 1]. |
| `render.unsorted-stops` | Stop offsets decrease. |

Radii: a radius larger than half of the shorter side is an error. It is not scaled down as CSS does (https://www.w3.org/TR/css-backgrounds-3/#corner-overlap). Scaling would silently change the shape the caller asked for, and an error makes the mistake visible.

## Golden tests

Seven scenes are rendered to 32×32 RGBA and compared byte-for-byte with the embedded files in `tests/data/render/`: `rect-border.rgba`, `rect-linear.rgba`, `rect-radial.rgba`, `rect-conic.rgba`, `shadow.rgba`, `mask.rgba` and `mixed.rgba`. Each file is 4096 bytes, 28,672 bytes in total. They are embedded with `nacar_embed_files` in `tests/unit/CMakeLists.txt`.

On a mismatch the test writes the actual image to `std::filesystem::temp_directory_path()/actual-<name>` and fails with that path, so the image can be inspected.

Goldens alone do not prove correctness, so the suite also has analytic checks: exact interior fills, untouched far pixels, half coverage on an axis-aligned edge, symmetric shapes, a whole-buffer clip equal to no clip, the radius of each corner, and gradient end pixels.

### Regenerating goldens

After a deliberate change to the renderer, regenerate the files from the current implementation:

```
NACAR_RENDER_UPDATE_GOLDENS=/absolute/path/to/tests/data/render \
  build/<preset>/tests/unit/nacar-test-render "every golden scene renders to its embedded golden bytes"
```

The variable must name an absolute directory. The test writes each scene to `<directory>/<name>`. Rebuild `nacar-test-render` afterwards so the embedded table is regenerated, review the changed images before committing them, and run the test again without the variable.

## Budget

The visual-test budget in the proposal is 150 ms for an 800×600 frame. This is information only: nothing fails on it.

The measured scene has 200 primitives: 80 rects (some with a linear gradient, some with a 2 px border), 60 shadows with blur 4 to 30, and 60 16×16 masks. Every primitive has an unclipped clip. The frame is painted with one full-target damage rectangle, with the release build (`-O2`, LTO, `-ffp-contract=off`) on AMD Ryzen 7 5825U, 16 logical CPUs, Linux. Each invocation times 15 repaints after 3 warm-up repaints and reports the median. Three invocations gave medians of 701, 691 and 628 ms, and a second set gave 613, 642 and 631 ms.

The median frame is about 630 ms, roughly four times the budget. Shadows account for almost all of it: the same scene without the 60 shadows paints in about 30 ms. The likely cause is the shadow evaluation (four Gaussian samples per pixel, each needing two `erf` calls and an `exp`), but this was not profiled. If the budget becomes a requirement, profile first, then consider a precomputed blur table. The measurement program is scratch and is not committed.
