# Linux

nacar builds and tests on Linux with GCC and Clang and the libstdc++ that comes
with them. This page records the measured compiler floor, the distributions
tested, the failures that remain, and how the AppImage is built and run.

## Compiler floor

Measured at commit 164bccb, before `main` (P1 to P11) was merged into this
branch. The full suite (808 tests) passed only with libstdc++ 16: GCC 16.2.1 and
Clang 23.1.7. Older toolchains built, but some time-zone tests failed. The
cause is in libstdc++'s time-zone code: libstdc++ bug 116110 reports the same
fault. P12 stops `TimeZone` from using that code (see
[Known failures](#known-failures)). The merged tree has not been measured per
distribution.

| Compiler | libstdc++ | Builds | Full suite |
|---|---|---|---|
| GCC 16.2.1 | 16 | yes | 808/808 |
| Clang 23.1.7 | 16 | yes | 808/808 |
| GCC 15.3.1 | 15 | yes | 807/808 (1 time-zone test) |
| Clang 21.1.8 | 15 | yes | 807/808 (1 time-zone test) |
| GCC 14.2.0 | 14 | yes | 805/808 on Debian 13 (3 time-zone tests); 802/808 on Ubuntu 24.04 (the same plus the Rust ABI build and `format`) |
| Clang 19.1.7 | 14 | yes | 805/808 on Debian 13 (3 time-zone tests) |
| Clang 18.1.3 | 14 | yes | 802/808 on Ubuntu 24.04 (3 time-zone tests, the Rust ABI build, `format`) |
| GCC 13.3.0 | 13 | yes | 802/808 on Ubuntu 24.04 (3 time-zone tests, the Rust ABI build, `format`) |

The Rust ABI build and `format` failures on Ubuntu 24.04 come from its cargo 1.75
and clang-format 18, described under Known failures. Debian 13 ships cargo 1.85
and clang-format 19, and passes both.

## Distributions

Measured at commit 164bccb. Each row is one container run of the presets named in the table. Debug and
release were built and tested with each distribution's own compilers, CMake,
Ninja, ccache, cargo, libclang, clang-format and tzdata, with Conan installed in a
virtual environment.

| Distribution | Compilers run | Presets | Result |
|---|---|---|---|
| Ubuntu 24.04 | GCC 13.3.0 (default), GCC 14.2.0, Clang 18.1.3 | debug (GCC 13, Clang 18); debug and release (GCC 14) | builds; see the compiler table |
| Debian 13 | GCC 14.2.0 (default), Clang 19.1.7 (default) | debug and release (GCC 14); debug (Clang 19) | builds; 805/808 |
| Fedora 43 | GCC 15.3.1 (default), Clang 21.1.8 | debug and release (GCC 15); debug (Clang 21) | builds; 807/808 |
| Arch Linux | GCC 16.2.1 (default), Clang 23.1.7 | debug and release (GCC 16); debug (Clang 23) | builds; 808/808 |
| openSUSE Tumbleweed | GCC 16.2.1 (default) | debug and release | builds; 808/808 |

The container runs execute as root, so the two tests that need an unreadable
file or directory report "Skipped", and ctest counts them as passed. Run as a
normal user to exercise them.

## Known failures

These are not caused by the Linux distributions themselves.

- Time zones (fixed by P12, to be confirmed by CI): the Apia skipped day, `timeOf` at the
  smallest and largest instants and the sub-minute local mean time offset in
  `tests/unit/base-time-zone-test.cc` failed on libstdc++ 13 and 14, and the Apia case on 15.
  P12 reads zones with nacar's own TZif engine instead of `std::chrono`, so `TimeZone` no longer
  depends on libstdc++'s time zone code, and those tests no longer exercise it. The distribution
  matrix in CI checks them on Ubuntu 24.04, Debian 13 and Fedora 43; that check is not run here.
  The one test that still uses libstdc++'s time zones is described in the next section.
- `format` (`tests/gates/CMakeLists.txt`) is registered only when the
  `clang-format` on the path reports version 23; otherwise configure logs
  "format test not registered". The gates job runs the same checker with LLVM
  23.1.5. clang-format 18 reports three differences the repository's formatter
  (clang-format 23) does not: `include/nacar/base/validate/validate.hxx:45`,
  `:64` and `tests/unit/base-validate-validate-test.cc:65`.
- Rust ABI test (`tests/abi/CMakeLists.txt`): `find_program(NACAR_CARGO cargo
  REQUIRED)` makes cargo mandatory at configure time, and `Cargo.lock` is
  version 4. cargo 1.75 (Ubuntu 24.04) fails with "lock file version 4 requires
  `-Znext-lockfile-bump`". cargo 1.85 and later work. bindgen also needs
  libclang.

## libstdc++ time-zone oracle

`tests/unit/base-time-tzif-oracle-test.cc` compares `TzifTimeZone` with
`std::chrono::time_zone` for every zone in `tzdata.zi`. It is built only on
Linux with libstdc++ 16 or newer: `tests/unit/CMakeLists.txt` requires the
`NACAR_LIBSTDCXX16` check, which fails when `_GLIBCXX_RELEASE` is below 16. On
libstdc++ 13 and 15 the oracle reports mismatches, so those versions are the
wrong reference. The mismatches match libstdc++ bug 116110, where transition
times are computed as UTC
([PR 116110](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=116110)). A patch
series posted in March 2026 is a partial fix, and no merge was found. The
oracle is the only code in the repository that calls the `std::chrono` time
zone functions.

## AppImage

`nacar-platform-check` and `libnacar.so` are built on
`quay.io/pypa/manylinux_2_28_x86_64` (glibc 2.28) with its newest gcc-toolset,
gcc-toolset-14 (GCC 14.2.1). libstdc++ is linked statically, so the program needs
only glibc. The highest glibc symbol version the binaries use is GLIBC_2.25.

Steps, run inside the container with a writable work folder:

1. Enable the gcc-toolset and create a virtual environment with `conan>=2,<3`,
   `cmake>=3.28,<4` and `ninja`.
2. Run the README's `conan install` command for the release build, with
   `conanfile.txt` copied into a writable folder (the source mount is read-only,
   and Conan writes `CMakeUserPresets.json` next to it).
3. Configure with the release preset:
   `cmake --preset release -S <source> -B <build> -G Ninja -DCMAKE_TOOLCHAIN_FILE=<conan>/conan_toolchain.cmake -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DCMAKE_CXX_COMPILER_LAUNCHER= -DNACAR_BUILD_TESTS=OFF "-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc" "-DCMAKE_SHARED_LINKER_FLAGS=-static-libstdc++ -static-libgcc"`.
   Tests are off because the image has no cargo.
4. Build: `cmake --build <build> -j 4 --target nacar-platform-check nacar_runtime`.
5. Package:
   `cmake -DNACAR_BUILD_DIR=<build> -DNACAR_SOURCE_DIR=<source> -DNACAR_APPIMAGETOOL=<appimagetool> -DNACAR_OUTPUT=<output>/nacar-platform-check-0.1.0-x86_64.AppImage -DNACAR_VERSION=0.1.0 -P <source>/packaging/linux/appimage/nacar-appimage.cmake`.
   The recipe installs into `<build>/AppDir`, adds the desktop entry, icon and
   `AppRun`, and runs appimagetool with `APPIMAGE_EXTRACT_AND_RUN=1`, so no FUSE
   is needed inside the build container.

appimagetool 1.9.1 is pinned: download
`https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage`
(15,092,216 bytes) and check it against
`ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0`, which matches
the digest GitHub publishes for the release.

Run it in any distribution with
`./nacar-platform-check-0.1.0-x86_64.AppImage --appimage-extract-and-run`. The
program prints `nacar`, `platform`, `compiler`, `standard_library`, `zone`, `utc`
and `uuid7`, and exits 0. On the final build of this branch it ran this way in
Ubuntu 24.04, Debian 13, Debian 12, Fedora 43, Arch Linux, openSUSE Tumbleweed
and Rocky Linux 9 (all exit 0).

The AppImage embeds libstdc++ 14. Since P12 its non-UTC zone lookups use
nacar's TZif engine, so they no longer inherit the libstdc++ 14 time-zone
problems above. The run described here was made before P12 and the AppImage has
not been rebuilt since; CI must confirm the rebuilt one. The zone name it
printed in the test containers was `Etc/UTC`.
