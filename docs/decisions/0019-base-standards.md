# 0019. nacar::base standards: one standard per problem

Status: Accepted, 2026-12-15 (owner).

## Context

Proposal §7 says the base layer is the place of the standards. For each common
problem there is one type and one rule, and a gate blocks what is forbidden. The
summary table is §7.11. The proposal names the problems: errors, dates and time,
text, money and numbers, identifiers, format and locale, async, logs, validation,
and JSON. This record covers Appendix C 0006. It does not record an item of the
owner's list in §28.

This record states what the base layer is today, against that table. It does not
redesign any module. Three related records hold the detail of some standards:
[ADR 0005](0005-time-zones-per-platform.md) (time-zone sources),
[ADR 0006](0006-environment-reads.md) (environment reads) and
[ADR 0007](0007-locale-ports-per-platform.md) (the locale port, which is accepted
and has no code).

### Modules and public folders

The base layer is nine CMake targets. Each one has its own public folder under
`include/nacar/base/`, and a private folder under `src/base/`:

| CMake target | Public folder | Private folder |
|---|---|---|
| `nacar::base-error` (interface) | `include/nacar/base/error/` | `src/base/error/` |
| `nacar::base-time`, `nacar::base-time-tzdata` | `include/nacar/base/time/` | `src/base/time/` |
| `nacar::base-text` | `include/nacar/base/text/` | `src/base/text/` |
| `nacar::base-money` | `include/nacar/base/money/` | `src/base/money/` |
| `nacar::base-id` | `include/nacar/base/id/` | `src/base/id/` |
| `nacar::base-async` | `include/nacar/base/async/` | `src/base/async/` |
| `nacar::base-log` | `include/nacar/base/log/` | `src/base/log/` |
| `nacar::base-validate` | `include/nacar/base/validate/` | `src/base/validate/` |
| `nacar::base-json` | `include/nacar/base/json/` | `src/base/json/` |

§5.3 of the proposal lists one core target, `nacar::base`. The repository splits
the layer into the targets above.

### Standards, one row per problem of §7.11

Status: "in place" means the type or rule exists in the repository. "partly"
means it exists with a different name or shape. "missing" means it does not
exist.

| Problem | Standard in §7.11 | Status in the repository | Where |
|---|---|---|---|
| Errors | `Result<T>` and `ErrorDefinition` | in place | `include/nacar/base/error/result.hxx`, `error-definition.hxx` |
| Dates and time | `Instant`, `CivilDate`, `CivilTime`, `Duration`, `Clock`, `TimeZone` | partly | see below |
| Text | UTF-8 in `std::string`; `nacar::text` | partly | see below |
| Money | `Money` | partly | see below |
| IDs | `Uuid7` | in place, randomness differs | `include/nacar/base/id/uuid7.hxx` |
| Format and locale | {fmt} for internal text; `tr()` and the locale port for users | partly | see below |
| Async | `Task<T>`, `TaskScope`, `std::jthread` | in place | `include/nacar/base/async/` |
| Logs | `nacar::log` | in place | `include/nacar/base/log/log.hxx` |
| Validation | `nacar::validate` | in place, different signature | `include/nacar/base/validate/` |
| JSON | `nacar::json` over yyjson | in place | `include/nacar/base/json/` |

Details, with the files that show them:

- **Dates and time.** `Instant` and `CivilDate` are in `time/instant.hxx` and
  `time/civil-date.hxx`. `CivilTime` is `std::chrono::hh_mm_ss<std::chrono::minutes>`
  (`time/civil-time.hxx`, line 10), as §7.2 says. `Clock` has `now()` and
  `steady()` (`time/clock.hxx`), with `SystemClock` in `system-clock.cc` and
  `ManualClock` in `include/nacar/test/manual-clock.hxx`. `TimeZone` is an
  abstract class with `name`, `toInstant`, `startOfDay`, `dateOf`, `timeOf` and
  `offsetAt` (`time/time-zone.hxx`). `Ambiguity` has `earliest`,
  `latest` and `reject`. The free functions are `systemTimeZone()`,
  `findSystemTimeZone()` and `findTimeZone(ianaName)`.
  Not in the repository: `nacar::Duration` (`RULES.md` says durations are
  `std::chrono::milliseconds`), `TimeZone::current()`, `TimeZone::named()` and
  `toLocal(Instant)` (§7.2 names them).
- **Text.** UTF-8 is the rule (`text/utf8.hxx`). Grapheme functions are in the
  namespace `nacar`: `graphemes`, `nextGraphemeBoundary`,
  `previousGraphemeBoundary` and `graphemeCount` (`text/grapheme.hxx`, lines 58
  to 63). `normalizeNfc` and `foldCase` are in `text/normalize.hxx`. §7.3 names
  `nacar::text::nfc()`, `nacar::text::graphemes()`, `words()` and `lines()`. The
  repository has no `words()` or `lines()`, and no `nacar::text` namespace.
  §7.3 names libunibreak for line and word breaks. [ADR 0010](0010-paragraph-layout.md)
  uses libunibreak for line breaks (owner decision, 2026-12-15).
- **Money.** `struct Money { std::int64_t minor; Currency currency; }`
  (`money/money.hxx`, lines 13 to 16) matches §7.4. `parseMoney` is in the same
  header. The repository has no `RoundingMode` and no `halfEven` default. §7.4
  asks for both.
- **Format and locale.** The logger uses `fmt::format_string` (`log/log.hxx`), and
  `base-log` links `fmt::fmt`. `std::format` does not appear in `include/` or
  `src/`. There is no `tr()` and no locale module. [ADR 0007](0007-locale-ports-per-platform.md)
  is accepted and has no code.
- **IDs.** `Uuid7` has `generate(const Clock&)`, `parse` and `fromBytes`
  (`id/uuid7.hxx`). The random bytes come from `secure-random.hxx` and the
  platform files `secure-random-linux.cc`, `secure-random-apple.cc` and
  `secure-random-windows.cc`. §7.5 says the generator is built "sobre `<random>`".
  The repository uses the operating-system random source (ADR 0004).
- **Async.** `Task` (`async/task.hxx`), `TaskScope` with a `std::stop_token`
  (`async/task-scope.hxx`), executors, a thread pool with `std::jthread`
  (`async/thread-pool.hxx`), `offload` and `attempt`. The banned gate rejects
  `std::future` and `std::async`.
- **Logs.** `nacar::log` is in `log/log.hxx` (namespace `nacar::log`). `info`,
  `warn` and the other calls check the format string at compile time. The Linux
  sink writes to `stderr` only (`log/platform-sink-linux.cc`, line 10). §7.8 also
  names journald; the repository has no journald sink. The Apple, Android and
  Windows sinks are in their own `-apple`, `-android` and `-windows` files.
- **Validation.** `validate(value, fields...)` is in the namespace `nacar`
  (`validate/validate.hxx`, line 73). Rules include `notEmpty()`, `length(n)` and
  `email()` (`validate/rules.hxx`). The member field is given with
  `field(name, &T::member, rules...)` (`validate.hxx`, lines 60 to 66), which takes a
  name first. §7.9 writes `field(&LoginDto::email, ...)` without a name.
- **JSON.** `nacar::json` (`json/convert.hxx`) has `toJson` overloads that write
  to a `Writer`, and `fromJson` overloads that return `Result<T>`. The parser is
  yyjson 0.12.0, from `conanfile.txt`.

Reference pages exist for `async`, `json`, `text`, `time` and `validate`
(`docs/reference/base/`). The error, id, log and money modules have none.

### Gaps that no gate checks

`std::format`, `<format>` and `detach()` are in §7.11 as forbidden, but the banned
gate does not check them (`tools/gates/banned-gate.cc`). See
[ADR 0016](0016-rulebook-flags-and-gates.md).

## Decision

- The base layer keeps one module per problem, as §7.11 asks. Each module is one
  CMake target and has one public folder, as listed above.
- The standards in the table are the ones the repository implements. A row marked
  partly or missing is open work. This record does not decide the open rows. The
  owner decides the naming and shape of `Duration`, `toLocal`, `RoundingMode`,
  words and lines, the locale port, and the journald sink.
- The time rules of §7.2 that are in `RULES.md` (section Time) stand: `Instant` is
  UTC, `CivilDate` is a day, `Clock` is injected, `system_clock::now()` is only in
  `SystemClock`, and durations are typed.

## Consequences

- A reader of §7.11 finds the nearest name in the repository, and the table above
  gives the file.
- The names differ from the proposal in several places (listed above). Code written
  from the proposal's examples will not compile against the repository.
- Line and word breaks are not implemented. §7.3 names libunibreak, and
  [ADR 0010](0010-paragraph-layout.md) uses libunibreak for line breaks, decided by
  the owner on 2026-12-15. Word breaks are not decided there.

## Alternatives

- One `nacar::base` target, as §5.3 lists it. The repository does not use one
  target. Each module declares its own dependencies in its `CMakeLists.txt`
  (for example `base-json` depends on `base-validate`, `base-text` and yyjson).
  The reason for the split is not written down in the repository.

## Sources

- Proposal §3.2, §5.3, §7, §7.1 to §7.11, §28 (no item on the base), Appendix C
  0006.
- Repository files as cited in the text, `RULES.md` (Time, Errors, Logging),
  `docs/reference/base/`, `conanfile.txt`, `src/base/*/CMakeLists.txt`.
