# nacar CLI

Binary `nacar`, built from `tools/cli/` (library `nacar::tools-cli`, plus
`tools/cli/main.cc`). It reads `nacar.toml` with toml++ 3.5.1 (MIT), which is
linked only into the CLI.

## Commands

| Command | Effect |
|---|---|
| `nacar --version` | Prints `nacar MAJOR.MINOR.PATCH` from the same `NACAR_VERSION_*` values that `src/capi/version.cc` reports through the C ABI. |
| `nacar --help`, `nacar help` | Prints the commands and the exit codes. |
| `nacar --fingerprint` | Prints the source fingerprint embedded in this binary: a SHA-256 over the sorted relative paths and digests of every file under `src/`, `include/`, `tools/cli/` and `conan/`, plus `conanfile.py`. A text file is hashed after CRLF becomes LF; a file with a NUL byte is hashed as its exact bytes. A cross build compares this value with its own source tree before it compiles `.nac` sources. It is not listed by `--help`. |
| `nacar check [path] [--format=text\|json]` | Validates the manifest at `path`, then compiles every `.nac` file under `<project>/src/` and reports its problems. `path` is a file, or a directory that contains `nacar.toml`. The default is the current directory. `--format=json` prints a JSON document instead of text. |
| `nacar compile <source.nac> --out <file>` | Compiles one `.nac` file to a bytecode blob and writes it to `<file>`. The build step that an app's CMake calls to embed bytecode. |

Any other first argument is an unknown command. With no arguments the CLI
prints the help to stderr. A command with extra arguments is a usage error.

## Exit codes

| Code | Meaning | Where the text goes |
|---|---|---|
| 0 | Success: the manifest is valid, every source compiles without a diagnostic, or `compile` wrote its output. A valid `check` prints nothing in text form. | stdout for `--version`, `--help` and `check --format=json`; nothing otherwise |
| 1 | The manifest or a source has a problem: a diagnostic. Every problem is printed. `compile` writes no output. | stdout for `check`, stderr for `compile` |
| 2 | Usage error: unknown command, bad arguments, missing or unreadable file, a path that is not a regular file, a bound exceeded, or a compiler failure that is not a source diagnostic. Nothing is written to stdout. | stderr |

The codes match `tools/gates` for the manifest checks. A compiler failure
with no diagnostic (for example `emit.call`, a construct the emitter does not
build yet) is exit 2, because the source is not known to be wrong.

## Output

One line per problem, in this form. The line and column are omitted when the
problem has no position in the file, such as a missing key; the file name is
still printed:

```text
<file>:<line>:<column>: <path>: <message> [<code>]
```

A manifest problem is printed with its TOML path. The file is the manifest
path as it was given. A source problem has no path, and it is printed with the
file relative to the project root, with `/` separators:

```text
src/app/App.nac:2:30: Number has no unit; only a bare 0 may omit it [check.missing-unit]: <detail>
```

The `: <detail>` suffix is printed only when the diagnostic has a detail.
Columns count Unicode code points, from 1, so a multi-byte character before
the problem is one column.

A usage error is one line on stderr:

```text
nacar: <message> [<code>]: <detail>
```

`<path>` is the TOML path of the key, such as `platforms.android.min-sdk`.
Array entries use a zero-based index, such as `rules.imports[0].from`.

### JSON

`nacar check --format=json` prints one JSON document on stdout, followed by a
newline. The writer is the base JSON writer, so every string is escaped:

```json
{"version":1,"diagnostics":[{"file":"src/app/App.nac","line":2,"column":30,"endLine":2,"endColumn":31,"code":"check.missing-unit","message":"Number has no unit; only a bare 0 may omit it","detail":""}]}
```

| Member | Type | Meaning |
|---|---|---|
| `version` | integer | The schema version, `1`. |
| `diagnostics` | array | Manifest problems first, then source problems in file order. |
| `file` | string | The manifest path as given, or a source path relative to the project root. |
| `path` | string | Only for manifest problems: the TOML path, such as `app.id`. Absent otherwise. |
| `line`, `column` | integer or `null` | The 1-based start. `null` when the problem has no position. |
| `endLine`, `endColumn` | integer or `null` | The 1-based end, exclusive, computed from the start and the length of the problem. `null` for a manifest problem, whose end is not known. |
| `code` | string | The stable code, such as `check.missing-unit`. |
| `message` | string | The message of the code. |
| `detail` | string | Free text for developers. Empty when there is none. |

Columns and line numbers count code points, from 1, as in the text form. The
JSON form is the same list as the text form, so each problem appears once.

## Sources

`nacar check` compiles each `*.nac` regular file under `<project>/src/`,
recursively. The project root is the directory of `nacar.toml`. Each file is
parsed and checked on its own. Imports are recorded but not resolved across
files yet, so an imported name is reported as unknown.

- Files are listed in byte order of their project-relative path, such as
  `src/app/App.nac` before `src/b.nac`. Problems of one file are ordered by
  offset, then by code. The listing does not depend on the platform.
- Directory symbolic links are not followed. A link that points back into
  `src` therefore cannot loop. Files that a directory link would reach are
  listed once, under their real directory.
- A file symbolic link to a regular file is read. A `.nac` entry that is not a
  regular file, such as a directory or a broken link, exits 2.
- The root `src` itself may be a link to a directory.
- A project without a `src` directory has no sources and is valid.

Bounds. Each is a usage error, exit 2, and nothing is printed to stdout:

| Bound | Value | Code |
|---|---|---|
| Size of one `.nac` file | `MAX_SOURCE_FILE_BYTES`, 4 MiB (the compiler's `syntax::MAX_SOURCE_BYTES`) | `cli.source-too-large` |
| Number of `.nac` files in `src` | `MAX_SOURCE_FILES`, 1024 | `cli.too-many-sources` |

The count is checked while `src` is listed, and the size while each file is
read. A bound therefore stops the run before the rest of the project is read.

## Compile

`nacar compile <source.nac> --out <file>` runs the same parse and check as
`nacar check`, then:

1. emits the bytecode program;
2. encodes it as a blob;
3. decodes the blob and verifies it again, as the runtime does when it loads a
   blob. A failure here is `cli.invalid-blob`, exit 2. It is a compiler bug.

Steps 1 to 3 run only when the source has no diagnostic. Otherwise the
diagnostics are printed to stderr in the text form, the exit code is 1, and no
file is written.

The output is written atomically. The blob goes to a temporary file in the
destination directory, which is then renamed over `<file>`. A failed compile
leaves an existing `<file>` byte-identical. Renaming over an existing file is
the documented behaviour of `std::filesystem::rename`: on POSIX it is `rename(2)`,
which replaces the target atomically; on MinGW, libstdc++ calls
`MoveFileExW` with `MOVEFILE_REPLACE_EXISTING`
(`libstdc++-v3/src/filesystem/ops-common.h`); on MSVC, the STL calls
`MoveFileExW` with `MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED`
(`stl/src/filesystem.cpp`). The temporary file is removed when the rename
fails. The output is not synced to disk before the rename.

The blob holds no path and no time. Two compiles of the same source give
identical bytes, wherever the source is.

The destination must not be the source: that is a usage error, `cli.usage`.
A destination whose directory is missing, or that is a directory, is
`cli.unwritable-output`, exit 2.

## Exit codes of the compile command

| Code | Meaning |
|---|---|
| 0 | The blob was written. Nothing is printed. |
| 1 | The source has a diagnostic. It is printed on stderr, and no file is written. |
| 2 | Usage error, a missing, unreadable or non-regular source, a source over the size bound, a compiler failure that is not a diagnostic, a blob that fails verification (`cli.invalid-blob`), or an output that cannot be written. |

Sections are checked in this order: `app`, `rules`, `plugins`, `platforms`,
then unknown top-level keys. Keys inside a table are visited in sorted order,
so the output is stable. A missing or wrong-type value is not also checked by
its value rule. A plugin name is checked before its value, so a bad name and a
bad value are both reported. A TOML syntax error stops the check, because the
document cannot be read past it.

## Manifest

The whole file is parsed before any value is accepted. Unknown keys and
tables are errors, so a typo cannot pass silently.

The manifest must be a regular file of at most `MAX_MANIFEST_BYTES`, which is
1 MiB (1 048 576 bytes). Both checks run before parsing, and a failure exits 2.
A larger file is `cli.manifest-too-large`. A path that is not a regular file,
such as a FIFO, a device or a directory named `nacar.toml`, is
`cli.not-regular-file`. The size is checked before the read and again while
reading, so a file that grows during the check is also rejected.

The CLI classifies a path before it reads it. On POSIX, `stat` decides: a path
that does not exist is `cli.missing-file`, any other `stat` error (such as
`EACCES` below an unsearchable directory) is `cli.unreadable-file`, and a type
other than a regular file is `cli.not-regular-file`. On Windows the CLI opens
the path with `CreateFileW` and zero desired access, which queries the
attributes without reading the file
([CreateFileW](https://learn.microsoft.com/windows/win32/api/fileapi/nf-fileapi-createfilew)).
`ERROR_FILE_NOT_FOUND` and `ERROR_PATH_NOT_FOUND` are missing, `ERROR_PIPE_BUSY`
means a named pipe whose instances are all connected, and any other error is
unreadable. The open handle then goes to
[GetFileType](https://learn.microsoft.com/windows/win32/api/fileapi/nf-fileapi-getfiletype):
only `FILE_TYPE_DISK` is a file, so a named pipe or a character device such as
`NUL` is `cli.not-regular-file`, and a directory (also a disk handle) is too.

| Key | Type | Required | Default | Rule (error code) |
|---|---|---|---|---|
| `app.name` | string | yes | none | Not blank (`validate.blank`). |
| `app.id` | string | yes | none | Reverse DNS: at least two dot-separated segments. Each segment is lower-case letters and digits and starts with a letter (`cli.invalid-id`). |
| `app.version` | string | yes | none | `MAJOR.MINOR.PATCH`, three decimal numbers with no leading zeros. A pre-release or build part is rejected (`cli.invalid-version`). |
| `app.edition` | string | no | none | Exactly four ASCII digits, a year such as `"2027"` (`cli.invalid-edition`). |
| `app.theme` | string | no | none | Not blank (`validate.blank`). |
| `rules.tokens` | string | no | `"strict"` | Only `"strict"` (`cli.invalid-value`). |
| `rules.comments` | string | no | `"forbid"` | Only `"forbid"` (`cli.invalid-value`). |
| `rules.previews` | string | no | `"required"` | Only `"required"` (`cli.invalid-value`). |
| `rules.accessibility` | string | no | `"strict"` | Only `"strict"` (`cli.invalid-value`). |
| `rules.imports` | array of tables | no | empty | Each entry is a `[[rules.imports]]` table with `from` and `allow`. |
| `rules.imports[].from` | string | yes, per entry | none | Not blank (`validate.blank`). |
| `rules.imports[].allow` | array of strings | yes, per entry | none | Each string is not blank (`validate.blank`). An empty array is valid. |
| `plugins.<name>` | boolean, string, or inline table of strings | no | none | The name starts with a lower-case letter and uses only lower-case letters, digits and hyphens (`cli.invalid-plugin-name`). |
| `platforms.android.min-sdk` | integer | no | none | At least 29 (`validate.out-of-range`). |
| `platforms.ios.min-version` | string | no | none | `MAJOR.MINOR` or `MAJOR.MINOR.PATCH`, decimal numbers with no leading zeros, and the major number is at least 16 (`cli.invalid-ios-version`). |

Notes on the rules:

- Each `rules.*` key accepts exactly one value, the default shown in the
  table. Any other string is `cli.invalid-value`.
- A plugin's value has one of three forms. `sqlite = true` is a boolean.
  `icons = "phosphor"` is a string. `notifications = { usage = "..." }` is an
  inline table. The table's keys belong to the plugin, so the CLI does not
  check them, but every value in it must be a string. Other value types are
  `cli.wrong-type`.
- `[platforms]`, `[platforms.android]` and `[platforms.ios]` are optional.
  An empty `[platforms.android]` table is valid.
- `platforms.android.min-sdk` is checked with the `range` rule of
  `nacar::validate` (`docs/reference/base/validate.md`), so its error is
  `validate.out-of-range`.

Required keys: `app.name`, `app.id` and `app.version`. When the whole `[app]`
table is missing, the CLI reports `app` once and does not report its keys.

## Error codes

Codes from the CLI catalog `nacar::cli_errors`:

| Code | Message |
|---|---|
| `cli.usage` | Wrong arguments for this command |
| `cli.unknown-command` | Unknown command |
| `cli.missing-file` | File does not exist |
| `cli.unreadable-file` | File cannot be read |
| `cli.not-regular-file` | Path is not a regular file |
| `cli.manifest-too-large` | Manifest file is larger than 1 MiB |
| `cli.source-too-large` | Source file is larger than 4 MiB |
| `cli.too-many-sources` | Project has more source files than the limit of 1024 |
| `cli.unreadable-directory` | Source directory cannot be read |
| `cli.unwritable-output` | Output file cannot be written |
| `cli.invalid-blob` | Compiled bytecode failed verification, which is a compiler bug |
| `cli.toml-syntax` | Manifest is not valid TOML |
| `cli.missing-key` | Required key is missing |
| `cli.unknown-key` | Key is not part of the manifest format |
| `cli.unknown-table` | Table is not part of the manifest format |
| `cli.wrong-type` | Value has the wrong type |
| `cli.invalid-value` | Value is not one of the allowed values |
| `cli.invalid-id` | Application id must be reverse-DNS: at least two dot-separated segments of lower-case letters and digits, each starting with a letter |
| `cli.invalid-version` | Version must be MAJOR.MINOR.PATCH with decimal numbers and no leading zeros |
| `cli.invalid-edition` | Edition must be a four-digit year |
| `cli.invalid-plugin-name` | Plugin name must start with a lower-case letter and use only lower-case letters, digits and hyphens |
| `cli.invalid-ios-version` | iOS minimum version must be MAJOR.MINOR or MAJOR.MINOR.PATCH and at least 16.0 |

Codes from `nacar::validate_errors` that the manifest can report:

| Code | Used for |
|---|---|
| `validate.blank` | `app.name`, `app.theme`, `rules.imports[].from` and each `rules.imports[].allow` entry |
| `validate.out-of-range` | `platforms.android.min-sdk` below 29 |
