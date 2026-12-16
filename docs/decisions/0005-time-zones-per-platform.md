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
| Linux | `TZDIR`, else `/usr/share/zoneinfo/<name>`, else the target of a `tzdata.zi` link line | `TZ` (forms below), else the target of the `/etc/localtime` link, else the bytes of a regular-file `/etc/localtime` |
| Android | the packed file `/apex/com.android.tzdata/etc/tz/tzdata`, else `/system/usr/share/zoneinfo/tzdata` | `TZ` (forms below), else the `persist.sys.timezone` property, else UTC |
| macOS, iOS | `/var/db/timezone/zoneinfo`, else `/usr/share/zoneinfo`, else the bundled copy | `TZ` (forms below), else `CFTimeZoneCopySystem` |
| Windows | the bundled copy | `TZ` (forms below), else `GetDynamicTimeZoneInformation` mapped through CLDR `windowsZones` |

- The bundled copy uses Android's packed format (a 24-byte header, 52-byte
  index entries, TZif blobs), so one reader serves Android's system file and the
  bundle. It is generated from a pinned IANA release and compiled into the
  library where a platform needs it (about 200 KB). On Linux a CMake option
  forces the bundled source so its code path is tested natively.
- Zone names are validated before they reach a file path: at most 39
  characters in total, at most 14 per `/`-separated component, only letters,
  digits, `.`, `_`, `-` and `+`, no empty component, no `.` or `..` component,
  and no component that starts with `-`. Every name from every source passes
  this check except a TZ path, which is the user's own choice as in glibc. A TZ
  path names a file to read and is never used to look up a zone by name.
- A `TZ` value is resolved after one leading `:` is stripped, in glibc's order.
  glibc checked on this machine: `EST5EDT` is both a zone file and a rule, and
  `TZ=EST5EDT` at 2006-03-20T12:00Z is EST, so the file wins.
  1. A value starting with `/` is a TZif file, opened under the injected root
     (`/` in production). It must be a regular file of at most 1 MiB. A missing
     or non-regular file is `time.tzdata-unavailable`; a larger file is
     `time.invalid-tzif`. Its name is the part after the last `zoneinfo/` when
     that part is a valid zone name, else the whole value.
  2. A valid zone name whose zone file exists is loaded by name, as before.
  3. Otherwise a POSIX TZ rule parsed by `parsePosixTz` is the zone: a
     `TzifTimeZone` with no transitions and the rule as its footer, so the rule
     runs on the same engine as a TZif footer. Its name is the TZ value. A valid
     zone name with no file that is also a rule, such as `UTC+3`, takes this path.
  4. Anything else fails: `time.invalid-time-zone-name` for text that is neither
     a name nor a rule, and `time.unknown-time-zone` for a valid name with no
     file and no rule (today's error).
  An empty `TZ` is UTC, as before. glibc also treats `:` as UTC and turns an
  unreadable or unknown value into UTC silently. nacar keeps `:` an error and
  fails on every such value instead of falling back to UTC.
- A regular-file `/etc/localtime` (Linux) gives its own bytes, at most 1 MiB,
  which must parse as TZif. Its name is the first zone file under the zoneinfo
  directory (`TZDIR` when it is set and readable, else `/usr/share/zoneinfo`)
  whose bytes are identical,
  found depth first in name order and skipping `posix`, `right`, `localtime`,
  `posixrules` and `Factory` at any depth. The walk lists at most 4096 entries in all,
  directories included, so a `TZDIR` of `/` cannot walk the whole file system. OpenJDK's `findZoneinfoFile` takes
  the first match in `readdir` order, which differs between file systems; nacar
  sorts each directory so that the name is the same everywhere. The OpenJDK
  source checked for this record skips hidden names, `ROC`, `posixrules` and
  `localtime`, and does not skip `posix`, `right` or `Factory`; the skip list
  here is the one the owner set. A symbolic link names its zone from its target
  as before; a link whose target has no `zoneinfo/` part, and whose target is a
  regular file, is read as a regular file, as glibc and OpenJDK read it. When no
  zone file matches, the name is `/etc/localtime`, the same convention as a TZ
  path outside zoneinfo: the bytes carry no zone name, and `GMT` would make
  `findTimeZone` return the rules of the real GMT zone instead of these bytes.
  OpenJDK falls back to `GMT` for both the name and the rules; nacar keeps the
  rules of the file's bytes. A match is mapped through the `tzdata.zi` link
  lines (`L <target> <alias>`) to its canonical target, so the hard links that
  backward names often are (`Asia/Calcutta` and `Asia/Kolkata`, `Etc/UCT` and
  `Etc/UTC`) give the canonical name, up to eight hops. Without `tzdata.zi` the
  matched name is kept.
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
- Lookups of the current zone and TZ forms share one resolver in `tz-source.cc`;
  each platform supplies only the name of its current zone and its zone data.

## Consequences

- Same answers on all five platforms for the same data version, and no
  dependency on experimental standard library features.
- A TZ path reads any regular file of at most 1 MiB that the process may read,
  and the TZif parser checks its content before use.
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
- tzset(3), TZ forms and glibc's fallback: https://man7.org/linux/man-pages/man3/tzset.3.html
- POSIX XBD 8.3, the TZ variable: https://pubs.opengroup.org/onlinepubs/9699919799/basedefs/V1_chap08.html
- OpenJDK `TimeZone_md.c`: https://github.com/openjdk/jdk/blob/master/src/java.base/unix/native/libjava/TimeZone_md.c
- OpenJDK `TimeZone.java`: https://github.com/openjdk/jdk/blob/master/src/java.base/share/classes/java/util/TimeZone.java
