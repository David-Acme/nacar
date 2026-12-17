# Size gate

`nacar-gate size <root>` checks the stripped size of the release binaries
against the budgets in `budgets/budgets.toml`. It reads the files that the
release preset built in `<root>/build/release`. Sources are in
`tools/gates/size-gate.{hxx,cc}`, the budget reader is in
`tools/gates/budget-file.{hxx,cc}` and the limit arithmetic is in
`tools/gates/budget-math.{hxx,cc}`. Its fixtures are the `gate-size-*` tests in
`tests/gates/CMakeLists.txt` and its unit tests are in
`tests/unit/tools-budget-file-test.cc` and `tests/unit/tools-budget-math-test.cc`.

## What is measured

For each size budget that applies to Linux, the gate:

1. Finds the file at `build/release/<path>`. A missing file is a pending row, not
   a failure.
2. Copies it to `build/release/gate-size/<index>-<basename>`.
3. Runs `strip` on the copy. The build output is never stripped in place.
4. Reads the size of the copy and compares it with the limit.
5. Prints the five largest sections of the copy from `size -A`, so an
   over-budget result shows where the bytes are.

Exit codes follow the other gates: 0 when every budget is met or pending, 1
when a budget is exceeded, 2 for a usage or setup error (no `build/release`,
an invalid budgets file, or a failed copy or strip).

## The budgets file

Each entry is one `[[budget]]` table:

| Field | Meaning |
|---|---|
| `name` | Unique name, used in messages. |
| `spec` | Where the number comes from. Required, shown in the review. |
| `kind` | `"size"` for this gate. |
| `target` | Name of the CMake target the file belongs to. |
| `path` | File path relative to `build/release`. |
| `unit` | `"bytes"` for size budgets. |
| `budget` | Number of bytes. Must be a non-negative number. |
| `margin_percent` | Allowed excess over the budget, in percent. Non-negative. |
| `platforms` | Non-empty array from `"linux"`, `"windows"`, `"macos"`. |

The limit is `budget * (100 + margin_percent) / 100`. A value at or below the
limit passes.

## Budgets

| Name | Target and path | Budget | Margin | Source |
|---|---|---|---|---|
| `size-hello-world` | `nacar-hello`, `examples/hello/nacar-hello` | 4 000 000 B (4 MB) | 0 % | Spec section 22, "binario hola mundo (nucleo, sin plugins)", desktop <= 4 MB. Pending until the target exists. |
| `size-libnacar` | `nacar_capi`, `src/capi/libnacar.so` | 14 232 B | 20 % | Provisional. Stripped size measured on the release preset with gcc 16.2.1. |
| `size-nacar-cli` | `nacar`, `tools/cli/nacar` | 682 264 B | 20 % | Provisional. Stripped size measured on the release preset with gcc 16.2.1, after `nacar check` and `nacar compile` embedded the `.nac` compiler. |

Section 22 writes its sizes in MB, and the budgets read MB as 10^6 bytes: the
SI prefix (IEC 80000-13). So 4 MB is 4 000 000 B. Reading it as MiB (2^20)
would allow 4.9 % more, which is a looser budget than the spec asks for.

`size-hello-world` is the section 22 budget. The two provisional entries are
not from section 22. They guard the C ABI library and the CLI against growth
while the hello world target does not exist yet.

The section 22 column for Android (APK per ABI <= 5 MB) and iPhone (<= 5 MB) is
not gated here. Those builds are not in this job.

## Margins and why

Section 22 budgets have a margin of 0 %. The number is the contract.

Provisional budgets use 20 %. They are the measured stripped size of the current
tree, so the margin only absorbs toolchain drift and small code changes. The
measurement was taken with gcc 16.2.1 on the development machine. The CI job
runs on ubuntu-24.04 with its default gcc, which produces different code, so the
first CI run may need a new measurement. When that happens, update `budget` and
the `spec` line together and say which toolchain measured it.

## Adding a target

1. Make the target build with the release preset and put the binary under
   `build/release` at a known path.
2. Add a `[[budget]]` table to `budgets/budgets.toml` with `kind = "size"`, the
   target name, the path relative to `build/release`, `unit = "bytes"`, the
   budget, a margin and `platforms = ["linux"]`.
3. Run `build/release/tools/gates/nacar-gate size .` from the repository root
   and check the new row.

A target that is not built yet appears as `pending: <path> is not built` and
exits 0. It does not fail the job, so a budget can be added before its target.

## Not decided

- Windows and macOS sizes are not measured in CI. The gate prints that sizes
  are measured on Linux only on those hosts, and exits 0.
- `bloaty` is not used. The gate uses `strip` and `size -A`, which are in the
  binutils package of the CI image. A per-section breakdown from bloaty would
  need a tool install.
- The hello world target (`nacar-hello`) does not exist yet. Its budget is
  pending until it does.
- The provisional budgets are not section 22 numbers and will be replaced when
  the first CI measurement is in.
