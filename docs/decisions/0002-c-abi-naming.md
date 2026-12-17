# 0002. C ABI naming, struct versioning and the C++ wrapper

Status: Accepted, 2026-12-14.

## Context

Rule A5 makes the public interface a C ABI (`include/nacar/nacar.h`) with a
header-only C++ wrapper (`include/nacar/nacar.hxx`). Rust reaches the same
functions through bindgen. Three questions need a recorded answer: how the C
names and structs are shaped, how a struct grows without breaking callers, and
which symbols leave the shared library.

## Decision

### Names and layout

- Every identifier starts with `nacar_`. Types are `struct nacar_*` tags. The
  header has no `typedef`, because C has no need for one and the banned list
  forbids it.
- Strings are `struct nacar_str { const char* data; size_t size; }`, UTF-8,
  never NUL-terminated by contract.
- Errors are `struct nacar_result { int32_t ok; nacar_str error_code;
  nacar_str error_message; }`. `ok` is 1 on success and 0 on failure. A success
  has an empty code and message, both with non-null data, so a binding can build
  a slice without a null check.
- Failure codes and messages point to the static catalog in
  `include/nacar/abi-errors.hxx` (`abi.null-argument`,
  `abi.struct-too-small`, `abi.invalid-app-id`).

### Struct versioning by size

- A descriptor starts with `uint32_t struct_size`. The caller sets it to
  `sizeof` of the struct it compiled against.
- The library requires `struct_size >= sizeof(descriptor)` and otherwise returns
  `abi.struct-too-small`. A larger value is accepted: the library reads only the
  prefix it knows, so a newer caller can pass fields appended at the end.
- Sources: Win32 `WNDCLASSEXW.cbSize`, documented as "Set this member to
  `sizeof(WNDCLASSEX)`" in
  https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-wndclassexw ;
  SDL3's `SDL_INIT_INTERFACE`, which zeroes an interface struct and stores its
  `sizeof` in a version field, in https://wiki.libsdl.org/SDL3/SDL_INIT_INTERFACE .
  The Win32 page gives no rule for larger values; accepting them is our choice
  and it is tested.
- Rejected: the Vulkan `sType` plus `pNext` chain
  (https://registry.khronos.org/vulkan/specs/latest/html/vkspec.html). It suits
  open sets of extensions. nacar has one descriptor per function, so a size
  prefix is enough.

### Ownership and failure

- `nacar_app_create` writes `*out_app = NULL` before it validates the
  descriptor, so every failure leaves the output null. A null output pointer is
  `abi.null-argument` and is not written.
- Check order: output pointer, descriptor pointer, `struct_size`, id data
  pointer, id grammar.
- A `nacar_str` with null data and size 0 is an empty id (`abi.invalid-app-id`).
  Null data with a non-zero size is `abi.null-argument`.
- `nacar_app_destroy(NULL)` does nothing.
- `nacar_app_id` has no error channel, so `NULL` returns an empty string with
  non-null data.
- An app id is reverse DNS: `^[a-z][a-z0-9]*(\.[a-z][a-z0-9-]*)+$`, at least
  two segments. Invalid UTF-8 and embedded NUL bytes are rejected because the
  grammar is ASCII and the length is taken from `size`, never from `strlen`.

### Threads

- `nacar_version_get` and `nacar_app_create` have no shared state; any thread
  may call them concurrently.
- `nacar_app_id` may be called from any thread, concurrently with other reads of
  the same handle. The returned pointer is valid until `nacar_app_destroy`.
- `nacar_app_destroy` must not run while another thread uses the same handle,
  and the handle must not be used afterwards.
- Verification of these rules in debug builds (spec section 6.2) waits for the
  first UI thread; F0-A has none.

### Visibility and exported symbols

- The library is built with `-fvisibility=hidden` and
  `-fvisibility-inlines-hidden`. `NACAR_API` marks the four exported functions.
- `abi/nacar.symbols` is the sorted list of exports, and the only one.
  `cmake/nacar-export-list.cmake` generates the linker input from it per
  object format (amended by ADR 0004): an exact version script on ELF
  (`global:` the listed names, `local: *`), an `-exported_symbols_list` on
  Mach-O, and nothing on PE, where `__declspec(dllexport)` on `NACAR_API`
  selects the exports. The version script is needed because libstdc++ puts
  `namespace std` under default visibility
  (see https://www.mail-archive.com/gcc-bugs@gcc.gnu.org/msg842137.html), so
  out-of-line `std::__sv_check` and `std::min<unsigned long>` appeared as weak
  default-visibility symbols in the clang debug build, but not in the GCC build.
  An exported `std::` symbol could interpose the host application's own copy.
- The `abi-symbols` ctest reads the built library (`nm -D --defined-only` on
  ELF, `nm -gU` on Mach-O, `llvm-readobj --coff-exports` on PE) and compares
  the exports with the list; on Mach-O it compares only the `nacar_` names,
  because the linker tools available outside macOS do not hide unlisted
  symbols. It also compares the list with every `NACAR_API` declaration under
  `include/nacar` and `src/capi`, since an exact export list hides a declared
  function that is missing from it.

### Naming tuned in clang-tidy

- `readability-identifier-naming` is tuned in the root `.clang-tidy` with
  `FunctionIgnoredRegexp` and `StructIgnoredRegexp` set to
  `^nacar_[a-z0-9_]+$`. The C names follow the C convention, and the public
  header is checked in every translation unit that includes it.
- `ParameterIgnoredRegexp` is `^out_app$`. It exempts the one snake-case
  parameter of the C ABI (`nacar_app_create`'s output), so the C name matches
  the plan. The regex is exact on purpose: any other snake-case parameter is
  still an error.
- Rejected: a `src/capi/.clang-tidy` that switches functions to `lower_case`. It
  would force every C++ helper in `src/capi` (`isAppId`, `textOf`, ...) into
  snake case, which contradicts the naming table in RULES.md. The exception
  stays limited to `nacar_` names.

### C++ wrapper

- `App` is move-only. It holds the handle in `std::unique_ptr` with a deleter
  that calls `nacar_app_destroy`, so a moved-from `App` holds null and destroys
  nothing, and the wrapper never destroys twice.
- `App::create` returns `Result<App>`. A known code maps to its catalog
  definition with empty `detail`. An unknown code (a newer library than the
  header) maps to `abi_errors::UNKNOWN_ERROR` (`abi.unknown-error`) with
  `detail` set to `code: message`. `definition` is never null, so callers may
  read `definition->code` without a check.
- `version()` is a free function returning `nacar::Version`.
- The wrapper calls only `nacar.h`. The only C++ types crossing the boundary are
  in the wrapper, which is not part of the library.

### Version and build

- `NACAR_VERSION_MAJOR/MINOR/PATCH` come from `project()` as compile
  definitions of the library and of the tests, so the version is written once.

### Memory and exceptions

- The library is built with `-fno-exceptions -fno-rtti`. An allocation failure
  inside libstdc++ aborts the process; no exception crosses the boundary.

### Rust

- Updated 2026-12-16: the bindgen-built check in `tests/abi/rust` is gone. The
  Rust check is the hello world of `bindings/rust`, a Cargo workspace with no
  registry dependencies and a committed `Cargo.lock`, run by the ctests of
  `tests/rust/CMakeLists.txt` (see `docs/reference/rust.md`).
- The Rust build is split into ctests joined by a fixture. `rust-build`
  (`FIXTURES_SETUP rust-workspace`) runs `cargo build --locked` with no preload
  and no sanitizer options, so cargo and `rustc` run as they do outside the
  sanitizers. `rust-hello` (`FIXTURES_REQUIRED rust-workspace`) runs the built
  binary directly. The library path comes from `LD_LIBRARY_PATH` (`DYLD_LIBRARY_PATH`
  on macOS, `PATH` on Windows), set by the test. `rust-test` runs `cargo test`
  only outside the sanitizers.
- Under the `asan` and `tsan` presets the library carries the sanitizer runtime
  dependency but the Rust binary does not link it. Only the `rust-hello` run
  preloads clang's runtime (`asan` or `tsan`) with `LD_PRELOAD`. Clang documents
  that a shared sanitized library needs the runtime to be loaded by the process
  (https://clang.llvm.org/docs/AddressSanitizer.html). The alternative
  `verify_asan_link_order=0` hides the check without loading the runtime first
  (https://github.com/google/sanitizers/issues/796), so it was not chosen.
- Leak detection is on for the Rust binary under `asan`. An earlier version
  preloaded the runtime into `cargo run`, so `rustc` ran instrumented and
  either LeakSanitizer (asan) or ThreadSanitizer (tsan) reported inside the
  compiler. The `ASAN_OPTIONS=detect_leaks=0` workaround from that version is
  gone, and the split removes its cause.

## Consequences

- A new function or struct field needs an entry here and in `abi/nacar.symbols`
  when it is exported. A removed or renamed export fails `abi-symbols`.
- A new struct field goes at the end. The library then has to treat a caller
  whose `struct_size` stops before the field as not providing it, and use a
  documented default. Descriptors have no such field yet.
- A new error code goes into `abi-errors.hxx`, into the wrapper mapping
  `detail::abiDefinition`, and into the tests in the same change.
- A new or changed declaration in `include/nacar/nacar.h` needs its line in
  `abi/nacar.abi`. The `abi-signatures` ctest fails until it is there. See
  `docs/reference/gates/abi.md`.
