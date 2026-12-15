# ABI signature gate

`nacar-gate abi <root>` compares the declarations in `include/nacar/nacar.h`
with the versioned list `abi/nacar.abi`. A declaration that is removed, changed
or added without a list update fails the gate. Sources are in
`tools/gates/abi-gate.{hxx,cc}`. The gate runs over the repository in ctest as
`abi-signatures` (`tests/abi/CMakeLists.txt`), its fixtures are the
`gate-abi-*` tests (`tests/gates/abi/`), and its unit tests are in
`tests/unit/tools-abi-gate-test.cc`.

`abi-symbols` is a different check: it compares the exported symbol names of
the built library with `abi/nacar.symbols`. `abi-signatures` compares the
signatures in the header with `abi/nacar.abi`. Both must pass.

## The list format

`abi/nacar.abi` has one line per declaration, in C spelling:

| Declaration | Line |
|---|---|
| Function | the prototype without `NACAR_API`, with its parameter names: `struct nacar_str nacar_app_id(const struct nacar_app* app)` |
| Struct | `struct` tag, then every field in order with its type: `struct nacar_str { const char* data; size_t size; }` |
| Opaque struct | `struct nacar_app;` |
| Enum | `enum` tag, then every constant with its value: `enum nacar_status { NACAR_STATUS_OK = 0, NACAR_STATUS_FAILED = 1 }` |

The lines are sorted in C byte order (`LC_ALL=C sort`), so a diff shows one
line per change. The gate does not check the order.

The normalized text is made from the header's tokens, so the list does not
depend on layout:

- Spacing, line breaks and comments do not matter. `char *p` and `char* p`
  give the same line.
- `NACAR_API` is dropped. Other macros are not expanded.
- Preprocessor lines are skipped. `extern "C" {` and its `}` are read through.
- Enum values are written out. An enumerator with no `=` gets the previous
  value plus one, so `A, B` and `A = 0, B = 1` give the same line.
- The `struct` keyword is kept, so a tag and a typedef of the same name stay
  distinct.

Parameter names and field names are part of the line. A rename fails the gate
until the list is updated, even though C does not treat a rename as an ABI
break. The list is also the documented API, so the stricter rule is intended.

Spelling is compared, not meaning. `char const*` and `const char*` give
different lines.

## Forms the gate does not read

The gate fails on a declaration it cannot read, and reports its line. It does
not skip it. The forms it does not read are:

- `typedef`, unions, arrays, bit-fields, function-pointer declarators, variadic
  parameters (`...`), variables and enum forward declarations.
- Enum values that are not integer literals (an expression or another
  enumerator). Leading-zero (octal) literals are also rejected.
- Any other token, such as a brace, bracket, colon or equals sign outside the
  forms above.

`docs/decisions/0002-c-abi-naming.md` says the header has no `typedef`, and the
banned gate forbids it in `include/`. The handles are `struct nacar_app;`.

## Changing the ABI on purpose

1. Edit `include/nacar/nacar.h`.
2. Run `ctest --preset <preset> -R abi-signatures`, or
   `nacar-gate abi .` from the repository root. Each line that must change is
   printed with its place:
   - `abi/nacar.abi:<n>: removed or changed, missing from nacar.h: <line>`
   - `include/nacar/nacar.h:<n>: added or changed, not in abi/nacar.abi (add
     this line there, see docs/reference/gates/abi.md): <line>`
3. Edit `abi/nacar.abi`: delete or replace the listed lines and add the new
   ones, keeping the file sorted in C byte order.
4. Commit the header and the list together, and say in the commit message why
   the change is intended.

A removed or changed line breaks programs compiled against the old header.
Make such a change only when it is intended.

## Where it runs

The gate is registered only when the build is not cross-compiling. The tool is
built for the target, so a cross-compiled `nacar-gate` cannot run on the host.
That is the same condition as `tests/gates`, which is not configured in a
cross-compiling build either. The `abi-symbols` test still runs there.
