# 0037. Shader formats per platform and DXC built from source

Status: Accepted, 2026-12-16 (auditor decisions on the DXC build, the licences and the clang-format pin).

## Context

The GPU device (`src/gpu/device.cc`) embedded one SPIR-V file and named the Vulkan driver. Every platform
therefore used SPIR-V, and macOS and Windows could not create a pipeline. The shader needs one compiled form per
platform: SPIR-V for Vulkan on Linux, DXIL for D3D12 on Windows, and a Metal library for Metal on macOS.

DXIL is produced by `slangc -target dxil`, which calls DXC (DirectX Shader Compiler). A DXIL container is signed
by the DXIL validator, and its hash is written then. Upstream says the validator is open source now (release notes,
`docs/ReleaseNotes.md` line 418: "DXIL Validator Hash is open sourced. [#6846]"), and that the compiler always uses
its internal validator and no longer searches for an external `DXIL.dll` (line 378). The only prebuilt DXC binaries
come from Microsoft's packages (NuGet, release tarballs). The auditor forbade them, so DXC is built from the source
of one pinned tag.

## Decision

### Shader formats per platform

`src/gpu/CMakeLists.txt` compiles `src/gpu/shaders/rect.slang` once per format and embeds the results:

| Platform | Embedded files | SDL format |
| --- | --- | --- |
| Linux | `rect.spv` (both stages) | SPIR-V |
| Windows | `rect.spv`, `rect.vertex.dxil`, `rect.fragment.dxil` | SPIR-V and DXIL |
| macOS | `rect.vertex.metallib`, `rect.fragment.metallib` | Metal library |

`embeddedShaderFormats` sets a format only when both stage files are embedded. `Device::create` passes that mask to
SDL through the `SDL_PROP_GPU_DEVICE_CREATE_SHADERS_*_BOOLEAN` properties and names no driver. SDL chooses the
backend. `chooseShaderFormat` then takes the first embedded format, in the order DXIL, Metal library, SPIR-V, that
`SDL_GetGPUShaderFormats` reports. If none is reported, the device fails with `gpu.shader-format-mismatch`.

### The NAMESPACE argument of `nacar_embed_files`

`nacar_embed_files(TARGET t NAME n [NAMESPACE ns] FILES ...)` places the table in `ns`. Without the argument the
namespace stays `nacar::test`, as before. The value must be a qualified C++ name (`^[A-Za-z_][A-Za-z0-9_]*(::[A-Za-z_][A-Za-z0-9_]*)*$`).
The check quotes its operand: `if(NOT ARG_NAMESPACE MATCHES ...)` accepted an empty value, because CMake expands
an empty variable to nothing in that position. The production table is `nacar::gpu::shaders`.

### DXC built from source

- Recipe `conan/recipes/recipes/dxc/all` (`dxc/1.10.2611`). It is a Conan tool, built for the build profile's host
  and used by `slangc` through `tool_requires` on Windows targets. `slangc` does not find `libdxcompiler.so` by
  itself: without `-dxc-path` the MinGW build failed with `failed to load downstream compiler 'dxc'` and
  `pass-through compiler not found`. `src/gpu/CMakeLists.txt` therefore finds `libdxcompiler.so` (or
  `dxcompiler.dll`) on `CMAKE_PROGRAM_PATH`, which the Conan toolchain fills with the tool packages' `bin`
  directories, stops with a fatal error when it is missing, and passes its directory to both DXIL compiles.
- C++ standard: DXC's root `CMakeLists.txt` sets `CMAKE_CXX_STANDARD 17`, and its bundled SPIRV-Tools stops at
  configure below 17. The recipe removes the toolchain's `cppstd` block, so the build profile's
  `compiler.cppstd` does not override that value, and drops `compiler.cppstd` from the package id, since the
  package is an executable tool. The Conan toolchain file runs inside `project()`, after DXC's `set`, so its
  value would win. A Windows runner's detected default profile has `compiler.cppstd=14`, and the MSVC job of the
  rust workflow failed with "SPIRV-Tools requires C++17 or later, but is configured for C++14". With the block
  removed, a Linux configure with `-s:b compiler.cppstd=14` completes.
- Source: the tag `v1.10.2611`, commit `b6a4228f970e6900a4caaf54e8ba95bf0d22f939`, archive sha256
  `ae787e1c69d5ce416567a0168fed1fa4d60e6bb8a20af8606ca5acd81809bfa5`. Submodules pinned by commit and sha256:
  `external/DirectX-Headers` (`980971e835876dc0cde415e8f9bc646e64667bf7`, sha256
  `b5a4b6d8806ff7f29f19879f83d015dbe8740676d4ca0b48647a789cc7773c4e`), `external/SPIRV-Headers`
  (`fb1379425b16e58dcbdda7be0f8604a7f5cdce78`, sha256 `392a1bdee677e72186fa1bebca50231bc66a3c266ea3288a8aec5f2ff61e0074`),
  `external/SPIRV-Tools` (`340b4c41f92610d914abbf3754ba2354856a580f`, sha256
  `ce7f4ac10730bd3efe0df201dcb0a2c7b058aef5342f1cbce9b704833cc78859`). Upstream publishes no digests for these
  archives, so the sha256 values were computed here from the archives fetched from GitHub.
- Targets: `dxcompiler`, `dxildll` and `dxv` only. Packaged: `libdxcompiler.so` and `libdxil.so` (Windows:
  `dxcompiler.dll` and `dxil.dll`), the `dxv` validator, and the licence texts. Tests, documentation and the other
  tools are off or not built (`LLVM_INCLUDE_TESTS`, `HLSL_INCLUDE_TESTS`, `SPIRV_BUILD_TESTS`, `CLANG_INCLUDE_TESTS`,
  `LLVM_INCLUDE_DOCS`, `LLVM_INCLUDE_EXAMPLES` and `HLSL_BUILD_DXILCONV` are OFF, `LLVM_TARGETS_TO_BUILD` is None
  upstream). `CMAKE_BUILD_TYPE=Release`.
- SPIR-V code generation cannot be switched off. `CMakeLists.txt` lines 136-138 set `ENABLE_SPIRV_CODEGEN` to ON
  as a normal variable on every host that is not Windows, which overrides any cache or `-D` value. The build
  therefore includes SPIR-V code generation and SPIRV-Tools. Turning it off would mean patching upstream source, and
  this recipe does not patch it.

### Source generation and clang-format

Upstream's HCT step regenerates some headers and, when clang-format is found, checks the results with it
(`cmake/modules/HCT.cmake`). The pinned upstream checker uses clang-format 17.0.6
(`.github/workflows/clang-format-checker.yml`). With the host's clang-format 23.1.5, the first build failed in the
compare step for `include/dxc/DXIL/tmp/DxilConstants.h.stamp`: the formatted output differed in 59 lines.

Options considered:

- **A prebuilt clang-format from PyPI.** Rejected: a third-party binary in the build chain is a supply-chain risk,
  and the project does not need it.
- **Building clang-format 17.0.6 from the LLVM source.** Tried four times and withdrawn. LLVM 17 needs its cmake
  archive, GCC 16 needs `-include cstdint`, and one attempt reached 172 of 619 steps at about 1.8 steps per minute
  before it was stopped. The decision was not to depend on it.
- **`HLSL_DISABLE_SOURCE_GENERATION=ON` with `CLANG_FORMAT_EXE` empty.** Chosen, and it is the configuration upstream
  supports. The lines of `cmake/modules/HCT.cmake` at `v1.10.2611` that decide the behaviour:
  - line 1: `HLSL_COPY_GENERATED_SOURCES` defaults to Off. Lines 11-13 make a missing clang-format fatal only when it is On.
  - line 2: `HLSL_DISABLE_SOURCE_GENERATION` defaults to Off.
  - lines 9-10: without clang-format the configure step prints a warning and continues.
  - lines 49-50 (inside `add_hlsl_hctgen`): with the option On, outputs written into the source tree return early.
  - lines 73-74: the formatting command is added only when `CLANG_FORMAT_EXE` is set.
  - lines 105-106: the compare step is added only when `CLANG_FORMAT_EXE` is set.

  An empty `-DCLANG_FORMAT_EXE=` makes CMake's `find_program` return without searching, so no host clang-format is
  used, whichever version is installed. CMake's documented behaviour, checked with a scratch project: an unset
  variable searches the path and finds `/usr/bin/clang-format`; an empty value gives `RESULT=[]`. Generated files in
  the build directory are therefore not formatted, and they are the same on every host. The configure step prints
  the warning from line 10 for the tool build, which is expected.

### Licences

The DXC record in `licenses/third-party.txt` lists `NCSA AND Apache-2.0 AND MIT AND BSD-3-Clause AND ISC AND
LicenseRef-Public-Domain AND Spencer-86 AND LicenseRef-Unicode-ConvertUTF-2004`. NCSA is added to
`licenses/allowlist.txt`, as are Spencer-86 and the Unicode notice below.

- **Spencer-86**: `lib/Support/regcomp.c`, `regexec.c`, `regerror.c`, `regfree.c`, `regex2.h` and related headers, with
  the notice "Copyright (c) 1992, 1993, 1994 Henry Spencer".
- **LicenseRef-Unicode-ConvertUTF-2004**: `include/llvm/Support/ConvertUTF.h` (lines 1-29) and `lib/Support/ConvertUTF.c`,
  with the Unicode, Inc. 2001-2004 notice. SPDX has no identifier that matches this text (Unicode-TOU and
  Unicode-DFS-2016 do not), so the full text is committed as `licenses/LicenseRef-Unicode-ConvertUTF-2004.txt`.
- Both are build-tool-only findings. They are compiled into the DXC tool that is built for the build, and nacar's
  libraries do not link them. `licenses/` records them so the gate sees each one.
- `Apache-2.0 WITH LLVM-exception` is recorded as `Apache-2.0`, because the gate splits expressions on ` AND ` and
  does not parse ` WITH `. This is a judgment call for the auditor to confirm.
- A search for CC-BY text found no matches in the DXC tree, its submodules, or the worktree's licences.
- Microsoft's packages are not used anywhere in the build.

### SDL DirectX on Windows

`conanfile.py` sets `sdl.directx = True` on Windows targets, which provides the D3D12 backend. SDL's DirectX code is
zlib-licensed. Its binary-size cost is in `docs/reference/gpu/device.md` under "Measured numbers".

## Consequences

- Windows targets need the DXC tool package. It is built once per cache key in CI. The CI cache
  (`.github/workflows/ci.yml` lines 31-35 and 150-154, and the matching steps in `platforms.yml`) restores
  `conan-home/p` under a key that hashes `conanfile.py`, `conan/profiles/*` and `conan/recipes/**`. A change to
  any recipe therefore rebuilds DXC once; with no change, the tool package is restored from the cache.
  The same directory also holds the build folders of packages (`p/b`). On this host that directory is 11 GB, which
  is an existing property of the cache, not something this change adds.
- The clang-format pin is the host's clang-format 23.1.5 for the repository's own format check. Upstream's
  clang-format 17.0.6 is not used anywhere.
- Windows hosts are not available here. The recipe supports Windows x86_64 and ARM64 with MSVC and clang-cl, and the
  Windows builds of DXC and of the DXIL compile were not run.
- The conan cache of this host still holds the `clang-format/17.0.6` recipe export. It cannot be removed without
  `conan remove`, which is forbidden for this work. Nothing in the repository references it.

## Proof

The proof ran on Linux x86_64 with GCC 16, against the package `dxc/1.10.2611#cf5263241727013a5f18972ea5d52672`
(package `38d020dd4a65559fd6676652b51a214a59781c31`), built from the pinned source above.

1. Build. `conan create conan/recipes/recipes/dxc/all --version=1.10.2611 -c tools.build:jobs=4` ended with
   `[1305/1305]` and `CREATE_DONE 0` (log: `build/scratch-dxc-src/conan-create-3.log`). The package step printed
   `Packaged 2 '.so' files: libdxcompiler.so, libdxil.so` and `Packaged 1 file: dxv`.
2. Identity. The packaged libraries are byte-identical to the build tree:
   `sha256sum` gives `351dd12c959a0a19b72da87bc981bb32c6830bee3ca9b66405382883b5cdf8bd` for `libdxcompiler.so` and
   `0154707cd059bed41a02c148a89cf667c20cda86d8bcf0f7431320cbf984e269` for `libdxil.so`, in both places.
3. Compile. For each stage, with the vertex stage shown:
   `slangc src/gpu/shaders/rect.slang -DNACAR_TARGET_D3D12 -DNACAR_STAGE_VERTEX -target dxil -profile sm_6_0 -stage vertex -entry vertexMain -dxc-path <package>/bin -get-dxc-path -o rect.vertex.dxil`
   printed `dxc path: <package>/bin/libdxcompiler.so` and exited 0. The directory form is the one that works: the path
   of the library file fails with `failed to load dynamic library`.
4. Container. Both files start with `DXBC`, and the declared container size equals the file size. The hash part
   (bytes 4 to 20) is not zero: vertex `d5c47769279284ca7354aa1b46ba0b32`, fragment `def4100428e86b4def5004a8506a2388`.
   The parts are `SFI0, ISG1, OSG1, PSV0, STAT, HASH, DXIL`. Sizes: `rect.vertex.dxil` 4680 bytes,
   `rect.fragment.dxil` 6560 bytes. The entry name `vertexMain` and the semantic `SV_VertexID` are in the vertex part.
5. Validation. `LD_LIBRARY_PATH=<package>/bin <package>/bin/dxv rect.vertex.dxil` printed `Validation succeeded.`
   and exited 0; the fragment stage did the same.
6. Negative control. One bit flipped at byte 4640 of a copy of the vertex container: `dxv` printed `Invalid record`,
   then `Validation failed.`, and exited 1.

The DXIL in this check was compiled and validated on Linux. It was not run by a D3D12 device, because no Windows
host is available here.

The first package had no shared libraries. The recipe searched the build folder's top level for `libdxcompiler.so`,
but the libraries are in `lib/`, and `copy` matched nothing without reporting it. The recipe now searches the build
folder recursively and fails when a library is missing. The build was run again, and the result above is from that run.

### Checks on this branch

Each row is one build tree on Linux x86_64 unless it says otherwise; the logs are in `build/scratch-ctest/`.

| Configuration | Build | Tests |
| --- | --- | --- |
| clang Debug (`build/clang-debug`) | 0 warnings, 0 errors | 2902 run, 100% passed, 0 failed, 3 skipped |
| gcc Debug (`build/debug`) | 0 warnings, 0 errors | 2902 run, 100% passed, 0 failed, 3 skipped |
| ASan and UBSan (`build/asan`) | 0 warnings, 0 errors | 2901 run, 100% passed, 0 failed, 3 skipped (`rust-test` is not registered under `NACAR_SANITIZE`) |
| gcc Release (`build/release`) | 0 warnings, 0 errors | 2902 run, 100% passed, 0 failed, 3 skipped |
| MinGW x86_64 Debug under Wine 11.23 (`build/mingw-x86_64-debug`, private prefix) | 0 warnings, 0 failed steps | 2648 run, 100% passed, 0 failed, 10 skipped |
| Android x86_64 Debug (`build/android-x86_64-debug`), cross-build only | 0 warnings, 0 failed steps | not run: the emulator was not used |

The three skips in the Linux runs are `without a Vulkan driver device creation reports gpu.device-unavailable`
(it runs under its own entry, `gpu-device-no-driver`, which passes), `display-platform-window-smoke` (it needs
`NACAR_DISPLAY_TESTS=1` and a display, and no window was opened here), and `rust-bindings-drift` (`bindgen` is not
installed). The ten Wine skips are those three plus seven guards in the tools tests: six skip when the process can
read a file or directory that has no read permission, and one skips because `mkfifo` is POSIX only.

clang-tidy, with `run-clang-tidy -j 2` on the six changed sources in the clang Debug compile database, reports 0
findings. The Windows and macOS test files, which the Linux compile database does not contain, were checked with
the same flags and report 0 findings. The first tidy run found 15 unique diagnostics in the new files (include-cleaner,
designated initializers, a redundant alias in the generated runtime header, and a `REQUIRE_FALSE` that Catch2
analysis reported); each was fixed without suppression.

The MinGW build first failed on the DXIL step because `slangc` could not load DXC (see the DXC section). The fix is
the `-dxc-path` rule above. With it, the MinGW tree compiles `rect.vertex.dxil` (4680 bytes) and
`rect.fragment.dxil` (6560 bytes) from the same Linux DXC package that the proof above uses.

Device creation on lavapipe, release, median of five samples, three processes: 98.1, 91.0 and 110.0 ms.
Measurements, sizes and mutants are in `docs/reference/gpu/device.md`.

## Amendment, 2026-12-17: Vulkan 1.1 floor and spirv-val always run

Status: Proposed (the auditor decides).

### Decision

- The Vulkan backend requests Vulkan API 1.1 when it creates the device. `src/gpu/device.cc` sets
  `SDL_GPUVulkanOptions.vulkan_api_version` to `VULKAN_API_VERSION_1_1` through
  `SDL_PROP_GPU_DEVICE_CREATE_VULKAN_OPTIONS_POINTER`. SDL 3.4.16 documents the field in `SDL_gpu.h`. A driver
  that offers only Vulkan 1.0 makes device creation fail with `gpu.device-unavailable`.
- `rect.slang` and `shadow.slang` compile with `-profile spirv_1_3` (was `spirv_1_0`). Each SPIR-V compile is
  followed by `spirv-val --target-env vulkan1.1` as a build step, not an optional one. The validator is
  `find_program(NACAR_SPIRV_VAL NAMES spirv-val REQUIRED)` on every platform that embeds SPIR-V (Linux and Windows).
  Configure fails without it. There is no warning-suppression flag.
- Build logs contain no slangc warning. The `E50011 "SPIR-V version too old"` warning is gone.

### Why

- Slang's SPIR-V backend is stable when it emits SPIR-V 1.3 and later. Support for SPIR-V 1.0, 1.1 and 1.2 is
  experimental (Slang user guide, `docs/user-guide/a2-01-spirv-target-specific.md` at
  `shader-slang/slang`, read on 2026-12-17).
- With `-profile spirv_1_0`, slangc printed `warning[E50011]: SPIR-V version too old` for every shader, including a
  trivial one. SDL_GPU creates a Vulkan 1.0 instance by default, which accepts only SPIR-V 1.0 modules. The two
  settings are therefore linked: the shader must come from the stable backend, so the device must request the
  Vulkan version that accepts it.
- SPIR-V 1.3 is core in Vulkan 1.1, so the floor is the lowest Vulkan version that accepts the module.

### What the floor excludes

- Vulkan 1.0-only drivers. On such a driver the device is not created, and the GPU backend returns an error
  instead of drawing.
- Android GPU is phase F4. The Android build does not compile the GPU device or embed shaders today, so no Android
  device changes behaviour with this amendment.

### Where spirv-val comes from

- Linux (CI and perf workflows): the distribution package `spirv-tools`. Every Linux install line in
  `.github/workflows/ci.yml`, `rust.yml`, `codeql.yml`, `platforms.yml` and `perf.yml` installs it. The package name
  was checked on each distribution: Debian and Ubuntu (`packages.debian.org/sid/spirv-tools`, Ubuntu `spirv-tools`),
  openSUSE (`software.opensuse.org/package/spirv-tools`), Arch Linux (`spirv-tools` in extra, 1:1.4.363.0-1) and
  Fedora (`spirv-tools` RPM).
- Windows and MinGW (built on Linux for a Windows target): `conanfile.py` adds
  `tool_requires("spirv-tools/1.4.357.0")` for Windows targets, next to `dxc`. The recipe comes from Conan Center.
  It defaults to `build_executables=True`, so it packages `spirv-val`. The Conan toolchain puts the tool's `bin`
  directory on `CMAKE_PROGRAM_PATH`, as it does for `slangc` and `dxc`.
- Licence: the recipe declares `license = "Apache-2.0"`. It is a build-context requirement (`tool:`), so it has no
  record in `licenses/third-party.txt`; `docs/reference/gates/licenses.md` lists the Windows profiles that carry it.
  `licenses/conan-graph.txt` has `tool:spirv-tools/1.4.357.0` and its build dependency `tool:spirv-headers/1.4.357.0`
  on each Windows line, and `nacar-gate licenses .` exits 0.

### Evidence

- `slangc src/gpu/shaders/rect.slang -target spirv -profile spirv_1_3 -entry vertexMain -entry fragmentMain -o rect.spv`
  exited 0 with no output. The same for `shadow.slang`. `spirv-val --target-env vulkan1.1` exited 0 for both.
- The embedded `rect.spv` and `shadow.spv` have `; Version: 1.3` in `spirv-dis --raw-id`. With
  `--target-env vulkan1.0` the validator exits 1, so the floor is enforced.
- The debug, ASan, clang-debug and MinGW build logs have no warning (`grep -ci warning` is 0). The release log has one ninja notice about its dependency log, not a compiler warning (ADR 0040, Measurements).

## Sources

- Slang user guide, SPIR-V target: https://github.com/shader-slang/slang/blob/master/docs/user-guide/a2-01-spirv-target-specific.md
- SDL 3.4.16, `SDL_gpu.h` (`SDL_GPUVulkanOptions`, `SDL_PROP_GPU_DEVICE_CREATE_VULKAN_OPTIONS_POINTER`)
- Conan Center recipe `spirv-tools/1.4.357.0` (Apache-2.0)
- Debian `spirv-tools` (sid): https://packages.debian.org/sid/spirv-tools
- openSUSE software: https://software.opensuse.org/package/spirv-tools
- Arch Linux package `spirv-tools`: https://archlinux.org/packages/extra/x86_64/spirv-tools/
- DirectXShaderCompiler, tag `v1.10.2611`: https://github.com/microsoft/DirectXShaderCompiler/tree/v1.10.2611
- Release notes: `docs/ReleaseNotes.md` at that tag (lines 378 and 418)
- `cmake/modules/HCT.cmake` and `CMakeLists.txt` at that tag (lines cited above)
- Slang: https://github.com/shader-slang/slang
- SDL 3.4.16 GPU: https://github.com/libsdl-org/SDL
- SPDX license list: https://spdx.org/licenses/
