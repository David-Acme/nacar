# Parameter-struct check

RULES.md requires a function with three or more parameters to take one
parameter struct. The check is the clang-tidy plugin `nacar-parameter-struct`,
decided in ADR 0034. Sources are in `tools/tidy/parameter-struct-check.{hxx,cc}`
and `tools/tidy/parameter-struct-module.cc`; the build is `tools/tidy/CMakeLists.txt`.

## Running it

- `cmake --build --preset clang-debug --target tidy` runs the canary and then
  `run-clang-tidy` over `src`, `tools`, `tests` and `examples`, with the plugin
  loaded by `-load`.
- `ctest -R tidy-parameter-struct` runs the fixtures in `tests/tidy/parameter-struct/`.
  Each case fails when the count of findings, the exit code, or the function
  name in the finding differs from what the case expects.
- `ctest -R configure-tidy-` runs three nested configures of the repository.
  With `NACAR_TIDY=OFF` and the Clang package unreachable, configure must
  succeed. With `NACAR_TIDY=ON`, a missing Clang package and a major mismatch
  must each fail with their message.
- `ctest -R tidy-plugin-no-clang-link` runs only with `NACAR_TIDY=ON`. It runs
  `readelf -d` on the plugin and fails if any `DT_NEEDED` entry matches
  `libclang` or `libLLVM`. The plugin must link no Clang or LLVM library: the
  official clang-tidy is statically linked and aborts when a second Clang is
  loaded into it (ADR 0034, link rule).

## Configuration

The plugin and the tidy target exist only when `NACAR_TIDY` is ON
(`option(NACAR_TIDY ... OFF)` in the root `CMakeLists.txt`). `CMakePresets.json`
sets it ON in `clang-debug` only, the preset that the CI gates job and the local
`tidy` workflow use. No other preset or workflow builds the tidy target, so
`asan`, `tsan`, `coverage`, `fuzz`, the release presets and the platform presets
configure without clang-tidy and without the Clang package.

With `NACAR_TIDY=OFF`, configure does not search for run-clang-tidy, clang-tidy
or the Clang package. With `NACAR_TIDY=ON`, configure stops with a message that
names what is missing:

- the host is not Linux. The link rule and the DT_NEEDED test are verified only
  on Linux;
- readelf is not found (the DT_NEEDED test needs it);
- run-clang-tidy is not found;
- clang-tidy is not found next to run-clang-tidy or on PATH;
- the Clang CMake package is not at `<prefix>/lib/cmake/clang`. `<prefix>` is
  derived from the real path of the clang-tidy binary (`/usr/bin/clang-tidy-23`
  resolves to `/usr/lib/llvm-23/bin/clang-tidy`, so the prefix is `/usr/lib/llvm-23`);
- the Clang major differs from the clang-tidy major, with `use one LLVM major for both`;
- the configuration cross-compiles, because the plugin is a host tool.

On success configure prints both versions:

```
-- nacar parameter-struct plugin: Clang 23.1.5 (/usr/lib/cmake/clang), clang-tidy 23.1.5 (/usr/bin/clang-tidy)
```

## What is reported

Every function, lambda and declaration with three or more parameters, once,
at its canonical declaration. Implicit functions and template instantiations
are not reported; a template is reported at its pattern.

## Exemptions

An exemption is an AST fact. A repository function is never exempt by name.

| Exemption | Fact the check reads | Fixture (green) | Negative control |
|---|---|---|---|
| Override of a virtual | the overridden method is declared in a system header | `green/external-virtual/override.cc` | `negative/external-virtual.cc` (2 findings) |
| Address passed to an external function | a function or a lambda converted to a function pointer is an argument of a system-header function | `green/external-address/address.cc`, `lambda.cc` | `negative/external-address.cc`, `negative/external-lambda.cc` |
| Lambda passed to an external function through a conversion or construction | a lambda is an argument of a system-header function, directly or through implicit conversions or a by-value construction (such as a `std::function` parameter) | `green/external-callback/callback.cc` | `negative/external-callback.cc` |
| Replaceable global allocation | `FunctionDecl::isReplaceableGlobalAllocationFunction` | `green/replaceable-new/allocation.cc` | `negative/operator-new.cc` |
| Redeclaration of a system function | the canonical declaration is in a system header | `green/redeclared-system/redeclaration.cc` | `negative/redeclaration.cc` |

A system header is a header that the compiler reaches through `-isystem` or
the system include path. The Conan packages of the build are passed with
`-isystem`; repository headers are not system headers.

## Fixtures

- `red/`: free-function, member, constructor, template, lambda,
  declaration-only, and `extern "C"` functions. Each has one finding.
- `green/`: one fixture per exemption. Third-party headers are in
  `external/` directories that the case passes with `-isystem`.
- `negative/`: the same shapes with the declaration in the repository. Each must
  report.

The fixtures are not compiled by any target. They are not in the compilation
database, so the tidy target does not read them.

## Tidy target

The tidy target has three steps. The canary runs first: the red free-function
fixture must produce one finding through the plugin. `run-clang-tidy` then runs
with `-load` and `-warnings-as-errors=*,-nacar-parameter-struct`, so the
existing findings do not fail the target until they are converted in batch F.
After that conversion the warning exclusion is removed and the target fails on
any finding.
