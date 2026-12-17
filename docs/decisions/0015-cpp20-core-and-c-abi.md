# 0015. C++20 core, public C ABI and the header-only C++ wrapper

Status: Accepted, 2026-12-15 (owner).

## Context

The proposal chooses C++20 for the core (§5.1, layer table) and a C ABI as the
only public boundary, with a header-only C++ wrapper on top (§6). The reasons
are in §6.1: the C++ ABI differs between MSVC, libstdc++ and libc++, the C ABI
does not, and a precompiled runtime then works with any toolchain. Rust, Zig and
C users get the same functions. §6.4 adds a Rust binding through bindgen, and
§28 item 8 decides that the state contracts for Rust wait until 1.x, while the C
ABI and bindgen cover 1.0.

This record covers Appendix C 0002. It does not record an item of the owner's
list in §28, except that §28 item 8 relies on the C ABI. The naming, struct
versioning and export rules are in [ADR 0002](0002-c-abi-naming.md). This record
does not repeat them.

What the repository has today:

- `CMakeLists.txt` sets `CMAKE_CXX_STANDARD` to 20, `CMAKE_CXX_STANDARD_REQUIRED`
  to ON and `CMAKE_CXX_EXTENSIONS` to OFF (lines 8 to 11).
- `include/nacar/nacar.h` is the C header. It declares four functions with
  `NACAR_API`: `nacar_version_get`, `nacar_app_create`, `nacar_app_destroy` and
  `nacar_app_id`. The handle `struct nacar_app` is opaque.
- `abi/nacar.symbols` lists the same four names.
- `include/nacar/nacar.hxx` is the header-only wrapper. It defines `App`, which
  is move-only and holds the handle in a `std::unique_ptr` with a deleter. It
  also defines `AppDesc` (one field, `std::string_view id`), `App::create`
  returning `Result<App>`, and `version()`. It calls only functions from
  `nacar.h`.
- `include/nacar/abi-errors.hxx` is a C++ header with the error catalog. Only
  `nacar.hxx` includes it.
- `src/capi/app.cc` defines `struct nacar_app { std::string id; }`. The C++ type
  stays behind the opaque pointer.
- `src/capi/CMakeLists.txt` builds the shared library target `nacar_capi`
  with `OUTPUT_NAME nacar`, and an alias `nacar::capi`.
- `tests/abi/abi-c-test.c` is a C program that uses the library, and
  `bindings/rust` is the Rust binding over `nacar.h`, with committed bindgen output (ADR 0002).

## Decision

- The core is C++20, with no compiler extensions.
- The only public ABI is `include/nacar/nacar.h`. No C++ type crosses it. The
  C++ wrapper in `include/nacar/nacar.hxx` is header-only and calls only
  functions from `nacar.h`.
- Symbols leave the shared library only if they are in `abi/nacar.symbols` (ADR
  0002).
- A C handle may point to a C++ object defined in a `.cc` file, as
  `struct nacar_app` does in `src/capi/app.cc`. The handle is opaque to callers.
- The Rust binding is generated from `nacar.h` with bindgen and is tested in CI.
  A safe Rust crate is outside this repository.
- A new public function or struct goes into `nacar.h`, into
  `abi/nacar.symbols`, and through the steps of ADR 0002.

## Consequences

- The public ABI has four functions. The wrapper is smaller than the example in
  §6.3 of the proposal.
- The shape of the handle and of the descriptor follows §6.2: a `nacar_` prefix,
  an opaque handle with `_create` and `_destroy`, and a POD descriptor whose
  first field is `struct_size` (`struct nacar_app_desc`).
- Where the code differs from the proposal, the code is what this record
  describes:
  - §5.3 lists the core target `nacar::capi`. The repository first named the
    target `nacar_runtime`, with the alias `nacar::runtime`. The owner renamed
    it on 2026-12-15 so that the code matches §5.3.
  - §6.2 describes errors as `nacar_result` plus `nacar_error { code, message }`.
    The header has `nacar_result` with two `nacar_str` fields (`error_code` and
    `error_message`), and no `nacar_error` struct.
  - §6.2 lists handles `nacar_state*` and `nacar_model*`. Only `nacar_app` exists.
  - §6.2 lists callbacks of the form `void (*)(void* user, ...)`. The header has
    none.
  - §6.2 says each function documents its thread rule in the reference and checks
    it in debug builds. ADR 0002 records the thread rules. The check waits for a
    UI thread, and `docs/reference/` has no ABI page.
  - §6.3 uses `app.open<...>()` and `app.run()`, and an `args` field in the
    descriptor. The wrapper has neither the methods nor the field.
  - §5.1 places layout in layer L4. The module for layout is not in `wave3`
    (see [ADR 0020](0020-flex-layout-yoga.md)).
- The C++ standard is set in one place. In the debug configuration,
  `compile_commands.json` has 118 C++ entries with `-std=c++20` and no GNU
  dialect flag. The one C entry uses `-std=c11`.

## Alternatives

- C++ as the public boundary. The proposal rejects it because the C++ ABI
  depends on the toolchain (§6.1).
- A larger C surface now, with callbacks and state handles. The proposal does not
  require it for F0. This record does not add it.

## Sources

- Proposal §5.1, §5.3, §6.1 to §6.4, §28 item 8, Appendix C 0002.
- Repository files: [CMakeLists.txt](../../CMakeLists.txt),
  `include/nacar/nacar.h`, `include/nacar/nacar.hxx`, `abi/nacar.symbols`,
  `src/capi/app.cc`, `src/capi/CMakeLists.txt`, `tests/abi/`.
- [ADR 0002](0002-c-abi-naming.md) for names, struct versioning and exports.
