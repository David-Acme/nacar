# 0005. Time zones: one TZif engine, one data source per platform

Status: Accepted, 2026-12-14. Result of spike S8 for time zones; locale stays
open.

## Context

`nacar::TimeZone` is a port (proposal §7.2). F0-A implemented it with
`std::chrono::get_tzdb()` and `current_zone()`. That works on Linux only:

- The Android NDK builds libc++ with `_LIBCPP_HAS_TIME_ZONE_DATABASE 0`; with
  NDK r27 and r30, `--target=aarch64-linux-android29` fails with "no member
  named 'get_tzdb'" (checked on the development machine).
- libc++ reads the database only on Linux (`tzdb.cpp` has `#error "unknown path
  to the IANA Time Zone Database"` elsewhere), so llvm-mingw has none. Apple
  enables it from macOS 15.4 and iOS 18.4 as experimental, above our floors.
- The MSVC STL reads the database from the system `icu.dll` (Windows 10 1903+),
  whose data can lag years behind IANA. Wine 10.20 added `icu.dll` with stubs
  that crash (bug 53354); Wine 11.23 ships a working ICU 72.1 whose tzdata is
  2022g (spike S8, `docs/spikes/s8-locale.md`).
- `current_zone()` and `get_tzdb()` throw when data is missing; with
  `-fno-exceptions` that is `std::terminate`, and `systemTimeZone()` had no
  error path.
- The proposal's fallbacks do not fit: Hinnant's date/tz throws on missing or
  malformed data, ICU4C is in the NDK only from API 31, and ICU4X is Rust.

## Decision

- nacar owns a TZif engine: a parser for TZif versions 1 to 4 (RFC 9636), the
  POSIX TZ rule of the footer for instants past the last transition, and the
  local-time resolution with `Ambiguity` (earliest, latest, reject). Every
  failure is a `Result`; nothing throws.
- A per-platform data source supplies raw TZif bytes for a zone name and the
  name of the current zone:

| Platform | Zone data | Current zone |
|---|---|---|
| Linux | `TZDIR`, else `/usr/share/zoneinfo/<name>`, else the target of a `tzdata.zi` link line | `TZ`, else the target of the `/etc/localtime` link |
| Android | the packed file `/apex/com.android.tzdata/etc/tz/tzdata`, else `/system/usr/share/zoneinfo/tzdata` | `TZ`, else the `persist.sys.timezone` property, else UTC |
| macOS, iOS | `/var/db/timezone/zoneinfo`, else `/usr/share/zoneinfo`, else the bundled copy | `TZ`, else `CFTimeZoneCopySystem` |
| Windows | the bundled copy | `TZ`, else `GetDynamicTimeZoneInformation` mapped through CLDR `windowsZones` |

- The bundled copy uses Android's packed format (a 24-byte header, 52-byte
  index entries, TZif blobs), so one reader serves Android's system file and the
  bundle. It is generated from a pinned IANA release and compiled into the
  library where a platform needs it (about 200 KB). On Linux a CMake option
  forces the bundled source so its code path is tested natively.
- Zone names are validated before they reach a file path: IANA names only
  (letters, digits, `_`, `-`, `+`, `/`), no empty component, no `.` or `..`.
- On a system zoneinfo directory (Linux, and Apple before the bundled copy), a
  name with no file is looked up in that directory's `tzdata.zi` link lines
  (`L <target> <name>`), and the target's file is loaded under the requested
  name. Debian and Ubuntu moved the backward names (`US/Eastern`,
  `Asia/Calcutta`) out of `/usr/share/zoneinfo` into `tzdata-legacy`, but
  `tzdata.zi` still lists them, and libstdc++ resolved them through that file
  before P12. At most eight link lines are followed, each target must pass the
  name check, and a missing or unreadable `tzdata.zi` means no link. The file is
  read only when a name has no file, and only up to the matching line.
- `std::chrono` tzdb stays in the test suite on Linux as an oracle: the engine's
  answers are compared with libstdc++ over the same million queries A1 used.

## Consequences

- Same answers on all five platforms for the same data version, and no
  dependency on experimental standard library features.
- nacar now parses untrusted binary input. The TZif parser, the POSIX rule
  parser and the packed-file reader are libFuzzer targets.
- Debian and Ubuntu keep the backward names that libstdc++ resolved before P12.
  The fallback needs `tzdata.zi` next to the zone files; without it, a backward
  name whose file is missing is unknown on that system.
- `systemTimeZone()` falls back to UTC without writing a log record: `base-log`
  depends on `base-time` (records carry an instant), so `base-time` cannot log
  without a dependency cycle. Callers that need the reason call
  `findSystemTimeZone()`, which returns the error.
- The bundled copy must be regenerated for each IANA release; Windows and the
  iOS fallback ship with the nacar release that contains it. Linux, Android and
  Apple use the data the OS updates.
- When the user disables automatic daylight saving on Windows
  (`DynamicDaylightTimeDisabled`), IANA rules and the OS disagree; nacar follows
  IANA and documents it.

## Sources

- RFC 9636 (TZif): https://www.rfc-editor.org/rfc/rfc9636
- libc++ time zone design: https://libcxx.llvm.org/DesignDocs/TimeZone.html
- libc++ `tzdb.cpp` (release/23.x): https://github.com/llvm/llvm-project/blob/release/23.x/libcxx/src/experimental/tzdb.cpp
- libc++ tzdb on Apple: https://github.com/llvm/llvm-project/pull/122010
- MSVC STL and ICU: https://github.com/microsoft/STL/issues/4331
- Wine `icu.dll` (bug 53354): https://bugs.winehq.org/show_bug.cgi?id=53354
- bionic time zone loading: https://android.googlesource.com/platform/bionic/+/master/libc/tzcode/bionic.cpp
- Android time zone APEX: https://source.android.com/docs/core/ota/modular-system/timezone
- `GetDynamicTimeZoneInformation`: https://learn.microsoft.com/en-us/windows/win32/api/timezoneapi/nf-timezoneapi-getdynamictimezoneinformation
- CLDR `windowsZones.xml`: https://github.com/unicode-org/cldr/blob/main/common/supplemental/windowsZones.xml
- Hinnant date/tz: https://github.com/HowardHinnant/date
- jiff platform notes (same design, Rust): https://docs.rs/jiff/latest/jiff/_documentation/platform/index.html
