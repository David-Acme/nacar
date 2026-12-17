# 0034. Parameter structs enforced by a clang-tidy plugin

Status: Accepted, 2026-12-16 (owner decision: the rule is machine-enforced, and
the enforcement is a clang-tidy plugin, not a text search).

## Context

RULES.md ("Parameters and dependencies") says that a function with three or
more parameters takes one parameter struct, and that every field is named with
a designated initializer at the call site. Nothing enforced it, so the rule
held only where a reviewer noticed.

The built-in `readability-function-size` check has a `ParameterThreshold`
option, but it cannot express the rule. Measured with clang-tidy 23.1.5:

- it does not match lambdas at the top level, and nested lambdas are not
  counted as functions;
- it does not match declarations that have no body, so a header declaration
  that nothing defines is never reported;
- it has no way to exempt a signature that another party fixes, such as an
  override of a third-party virtual, a function whose address is passed to a
  third-party API, or a replaceable `operator new`.

The phase-1 measurement of the tree (threshold above two, 163 unique findings)
split into 138 findings in nacar code, 19 in signatures that a third party
fixes (18 in the fontconfig and ICU fakes, and the Yoga measure callback in
`src/layout/layout-tree.cc`), and 6 replaceable global `operator new` and
`operator delete` overloads in `tests/alloc`.

Checking the rule with text patterns cannot see overrides, the type of an
address that is passed, or which declaration is canonical, so it would need
the same exemptions written as fragile patterns.

## Decision

The rule is enforced by a clang-tidy plugin, `nacar-parameter-struct`, built
from `tools/tidy/` and loaded by the tidy target with `-load`. The check reads
facts from the AST:

- It reports every function, lambda and declaration with three or more
  parameters. Implicit functions and template instantiations are skipped, so a
  template is reported once at its pattern.
- It reports each function once, at its canonical declaration. A lambda is
  reported at its call operator.
- It exempts four facts, and nothing else:
  1. a method that overrides a virtual declared in a system header;
  2. a function whose address, or a lambda converted to a function pointer,
     is an argument of a function declared in a system header, and a lambda
     that is an argument of such a function, directly or through implicit
     conversions or a by-value construction (such as a `std::function`
     parameter);
  3. a replaceable global allocation function, as
     `FunctionDecl::isReplaceableGlobalAllocationFunction` defines it;
  4. a redeclaration whose canonical declaration is in a system header.

"System header" is the compiler's own notion: a header reached through an
`-isystem` directory or the system include path. Conan packages are passed with
`-isystem` (checked in `build/clang-debug/compile_commands.json`), so their
headers are system headers. Repository headers are never system headers, so a
repository declaration cannot use an exemption.

The plugin and the tidy target exist only when the option `NACAR_TIDY` is ON.
It is OFF by default, and `CMakePresets.json` sets it ON in `clang-debug` only.
With the option ON, the clang-tidy binary is resolved with
`get_filename_component(... REALPATH)` before the LLVM prefix is derived, so
`/usr/bin/clang-tidy-23` (a symlink into `/usr/lib/llvm-23/bin`) finds
`/usr/lib/llvm-23/lib/cmake/clang`. `find_package(Clang CONFIG)` reads that
package. Configure fails when the package is missing or when the Clang major and
the clang-tidy major differ, and prints both versions:

```
-- nacar parameter-struct plugin: Clang 23.1.5 (...), clang-tidy 23.1.5 (...)
```

The tidy target fails when the plugin does not build, when `-load` fails, or
when a canary does not produce the expected finding. The canary runs the red
free-function fixture through the same plugin first, so a check that is not
registered cannot pass silently.

Fixtures are in `tests/tidy/parameter-struct/`, and the ctest entries
`tidy-parameter-struct-*` run them through `cmake/nacar-check-parameter-struct.cmake`:

- seven red fixtures, one per kind: free function, member, constructor,
  template, lambda, declaration without a body, and an `extern "C"` function;
- five green fixtures, one per exemption, with the third-party header in a
  directory passed with `-isystem`: override, function address, lambda
  converted to a function pointer, replaceable `operator new`, and
  redeclaration of a system-header function;
- five negative controls with the same shapes, where the declaration is in the
  repository and the check must report it.

The tidy target runs the same check with `-load` over the repository. The
check is an error in the tidy target only after the existing findings are
converted (batch F); until then the tidy target lists them as warnings.

## Link rule

The plugin links no Clang or LLVM library. Its Clang and LLVM symbols resolve
from the clang-tidy process when `-load` loads the plugin. `tools/tidy/CMakeLists.txt`
passes the Clang include directories and nothing else. The ctest entry
`tidy-plugin-no-clang-link`, registered only with `NACAR_TIDY`, runs `readelf -d`
on the built plugin and fails if any `DT_NEEDED` entry matches `libclang` or
`libLLVM`.

The reason was measured. The official LLVM 23.1.5 Linux tarball's clang-tidy is
statically linked: its `lib/cmake/clang/ClangConfig.cmake` sets
`CLANG_LINK_CLANG_DYLIB "OFF"`, and `readelf -d` on its `bin/clang-tidy` lists
only libm, libz, libstdc++, libgcc_s, libc and the dynamic loader. A plugin that
also links `libclang-cpp.so` loads a second copy of Clang into that process.
With the tarball clang-tidy, the plugin aborted with exit 134 and
`LLVM ERROR: support is already registered for analysis: AnalysisName(PointerFlowAnalysisResult)`,
then `free(): double free detected`. The Arch clang-tidy uses the shared
`libclang-cpp.so`, so only the static toolchain shows the abort. Linked to
nothing, the plugin loads with either clang-tidy, reports the canary finding,
and `-list-checks` shows the check.

This follows LLVM's clang-tidy plugin pattern. The clang-tools-extra test
plugin `CTTestTidyModule` is declared with `llvm_add_library(... MODULE ...
PLUGIN_TOOL clang-tidy)` (`clang-tools-extra/test/CMakeLists.txt`, llvm-project
`llvmorg-23.1.5`, read through a web fetch). The rule here rests on the
measurement above, not on that citation: the fetch showed the `MODULE` and
`PLUGIN_TOOL` lines, and it did not show how `AddLLVM.cmake` implements
`PLUGIN_TOOL` or that the file lists no Clang library.

## Consequences

- Only configurations with `NACAR_TIDY=ON` need run-clang-tidy, clang-tidy and
  the Clang CMake package of the same LLVM major. The CI gates job installs the
  LLVM 23.1.5 tarball, which contains `lib/cmake/clang/ClangConfig.cmake` and
  `include/clang-tidy`, so the job gets both from one source. Every other
  configuration, including sanitizer, coverage, fuzz, release and platform
  builds, configures and builds without the plugin.
- With `NACAR_TIDY=ON`, a cross-compiling configuration is an error: the plugin
  is a host tool, and a plugin built for the target would not load into the host
  clang-tidy.
- With `NACAR_TIDY=ON`, a non-Linux host is an error too. The link rule and the
  DT_NEEDED test were verified only on Linux, so the option is refused on other
  hosts rather than assumed to work there.
- Exemptions follow the compiler's system-header rule. A fake library header
  that a test passes with `-isystem` is exempt; the same header included with
  quotes is not. The fakes in `tests/support/` are not vendored, so they include
  the library's own header from the system development package (see the gate
  reference for the package list).
- A repository function cannot be exempted by name. Only the four facts above
  exempt a function, and the fixtures test each of them.

## Alternatives

- `readability-function-size` with `ParameterThreshold: 2`. Rejected: no
  exemption can be expressed, and the lambda and declaration gaps above leave
  part of the rule unchecked.
- A text gate in `tools/gates`. Rejected: it cannot see overrides, address-of
  arguments or canonical declarations.
- Vendoring the fake headers so they are local. Rejected: the fontconfig
  licence (HPND-sell-variant) is not on the licence allowlist of the
  repository, so the fakes include the system headers instead.
- Listing exempt function names. Rejected: a list is not a compiler fact, and it
  rots when the function is renamed.
- Linking the plugin to `clang-cpp` or `libclang-cpp.so`, the usual
  `target_link_libraries` for a Clang plugin. Rejected: with the static official
  clang-tidy it loads a second copy of Clang and aborts (see the link rule).
