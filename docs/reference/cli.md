# nacar CLI

Binary `nacar`, built from `tools/cli/` (library `nacar::tools-cli`, plus
`tools/cli/main.cc`). It reads `nacar.toml` with toml++ 3.4.0 (MIT), which is
linked only into the CLI.

## Commands

| Command | Effect |
|---|---|
| `nacar --version` | Prints `nacar MAJOR.MINOR.PATCH` from the same `NACAR_VERSION_*` values that `src/capi/version.cc` reports through the C ABI. |
| `nacar --help`, `nacar help` | Prints the commands and the exit codes. |
| `nacar check [path]` | Validates the manifest at `path`. `path` is a file, or a directory that contains `nacar.toml`. The default is the current directory. |

Any other first argument is an unknown command. With no arguments the CLI
prints the help to stderr. A command with extra arguments is a usage error.

## Exit codes

| Code | Meaning | Where the text goes |
|---|---|---|
| 0 | Success, or the manifest is valid. A valid `check` prints nothing. | stdout (for `--version` and `--help`) |
| 1 | The manifest is invalid. Every problem is printed. | stdout |
| 2 | Usage error: unknown command, bad arguments, missing or unreadable file, a path that is not a regular file, or a manifest larger than `MAX_MANIFEST_BYTES`. | stderr |

The codes match `tools/gates`.

## Output

One line per problem, in this form. The line and column are omitted when the
problem has no position in the file, such as a missing key; the file name is
still printed:

```text
<file>:<line>:<column>: <path>: <message> [<code>]
```

A usage error is one line on stderr:

```text
nacar: <message> [<code>]: <detail>
```

`<path>` is the TOML path of the key, such as `platforms.android.min-sdk`.
Array entries use a zero-based index, such as `rules.imports[0].from`.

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
| `cli.missing-file` | Manifest file does not exist |
| `cli.unreadable-file` | Manifest file cannot be read |
| `cli.not-regular-file` | Manifest path is not a regular file |
| `cli.manifest-too-large` | Manifest file is larger than 1 MiB |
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
