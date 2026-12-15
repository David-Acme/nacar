# 0006. Environment reads and the concurrency-mt-unsafe function set

Status: accepted, 2026-12-14. Tunes the baseline of ADR 0001.

## Context

Zone resolution reads `TZ` and `TZDIR` from the process environment (ADR 0005).
On POSIX the only way to read them is `getenv`. The clang-tidy check
`concurrency-mt-unsafe` flags `getenv` with its default function set, and the
repository bans `NOLINT`, so every read would have needed a suppression, and
the Windows CRT `getenv` is marked with C4996 under MSVC `/sdl`, which turns
the warning into an error.

The glibc manual tags `getenv` as `MT-Safe env`. That tag says the function
reads the environment without guards against concurrent modification, so it is
safe while nothing modifies the environment. The same manual tags `setenv` and
`clearenv` as `MT-Unsafe const:env`, the writers that make the reads unsafe.
Source: GNU C Library reference manual, https://sourceware.org/glibc/manual/latest/html_mono/libc.html
and "Other Safety Remarks", https://sourceware.org/glibc/manual/latest/html_node/Other-Safety-Remarks.html.

POSIX does not require `getenv` to be thread-safe against concurrent
modification of the environment, so the flag on `getenv` reports a risk that
nacar removes by never writing the environment.

## Decision

- `.clang-tidy` sets `concurrency-mt-unsafe.FunctionSet: glibc`. Every other
  function that the glibc set marks unsafe stays flagged, `localtime` among
  them. Only the `MT-Safe env` readers leave the set.
- Measured with clang-tidy 23.1.5 on one file that calls `std::getenv` and
  `std::localtime`:

  | FunctionSet | std::getenv | std::localtime |
  |-------------|-------------|----------------|
  | glibc       | not flagged | flagged        |
  | posix       | flagged     | flagged        |
  | any         | flagged     | flagged        |

- Environment reads go through one function, `nacar::tz_detail::environmentValue`
  (`src/base/time/environment.hxx`). Its POSIX implementation is
  `environment-posix.cc` and calls `std::getenv`. Its Windows implementation is
  `environment-windows.cc` and calls `GetEnvironmentVariableW`, with UTF-8 to
  UTF-16 conversion and back, so the Windows CRT `getenv` never appears in
  portable or Windows code.
- nacar never writes the environment. The banned gate
  (`tools/gates/banned-gate.cc`) rejects `setenv`, `unsetenv`, `putenv`,
  `clearenv`, `_putenv`, `_putenv_s`, `_wputenv`, `_wputenv_s`, `_tputenv`,
  `_tputenv_s`, `SetEnvironmentVariable` (the macro that `UNICODE` selects),
  `SetEnvironmentVariableA`, `SetEnvironmentVariableW`, `SetEnvironmentStrings`,
  `SetEnvironmentStringsA` and `SetEnvironmentStringsW`. The unsuffixed Win32
  names are listed because `nacar_apply_platform` defines `UNICODE` on Windows,
  so code that calls `SetEnvironmentVariable` reaches the W function without
  any `W` in its source.
- `TZ` and `TZDIR` are read when a zone is first resolved. A host that modifies
  the environment concurrently with nacar is outside the contract.

## Consequences

- `concurrency-mt-unsafe` keeps guarding the rest of the glibc set, so new
  calls to, for example, `localtime` or `strtok` are still reported.
- The Windows build has no CRT `getenv` call, which keeps it clean under `/sdl`.
- `getenv` ignores the setuid rule. glibc recommends `secure_getenv` for
  general-purpose libraries that a setuid program may load. nacar reads `TZ`
  with `getenv`, so a setuid host that sets `TZ` changes the zone that nacar
  resolves. Changing this is a one-line change in `environment-posix.cc` for
  glibc hosts; the decision to keep `getenv` is recorded here.
- Reverting this decision means restoring the default function set in
  `.clang-tidy` and adding a suppression at the read, which the repository
  forbids, so the reversal must come with a new ADR.
