# nacar::base time

Module `base-time`: `include/nacar/base/time/{civil-date,civil-time,instant,time-errors,time-zone}.hxx`
and `src/base/time/`. The fixed-offset test zone is `include/nacar/test/fixed-zone.hxx`.

## Civil time

`CivilTime` is `std::chrono::hh_mm_ss<std::chrono::minutes>`: a time of day at minute precision.

`parseCivilTime` accepts exactly five bytes in the form `HH:MM`: two ASCII digits, a colon, two
ASCII digits, hours from 00 to 23 and minutes from 00 to 59. Any other text fails with
`time.invalid-time`, including `24:00`, `9:30` and text with a trailing space.

`formatCivilTime` writes `HH:MM`. It fails with `time.invalid-time` for a negative time or for
24 hours or more.

## Time zones

`findTimeZone(name)` returns the zone for an IANA zone name or link from the tz database. Names
are matched exactly: case, spacing and a trailing slash all count, so `america/new_york` fails.
An unknown name fails with `time.unknown-time-zone`, and so does a name that is not a valid IANA
name. The error detail holds the name.

- `name()` returns the name the zone was looked up by. `findTimeZone("US/Eastern")` reports
  `US/Eastern`, not `America/New_York`. A link has the same offsets as its target.
- Looking up the same name again returns the same object. Zone objects live for the whole process.
- `nacar::test::FixedZone` has a constant offset, clamped to -23:59 through +23:59. Its name is
  `UTC` for a zero offset, otherwise `UTC+HH:MM` or `UTC-HH:MM`.

### Where the zone data comes from

Each platform reads the zone data from its own source, and every source feeds the same TZif
reader. ADR 0005 has the table. In short, Linux and Android read the copy the system keeps,
Apple reads the system copy and falls back to nacar's bundled copy, and Windows uses the bundled
copy. A build with `NACAR_TZDATA_SOURCE=bundled` uses the bundled copy on every platform. The
bundled copy is one pinned IANA release, so its rules can differ from a system copy that is newer
or older.

On a system zoneinfo directory, a name with no file is looked up in that directory's `tzdata.zi`
link lines, and the target's data is loaded under the requested name. This keeps backward names
such as `US/Eastern` working on Debian and Ubuntu, which ship them in a separate package. At most
eight links are followed. A missing or unreadable `tzdata.zi` means no link, so the name is
unknown. ADR 0005 has the details.

### The system zone

`findSystemTimeZone()` returns the zone the platform reports as current. When the `TZ` variable is
set, it names the zone, in one of these forms. The leading `:` that glibc allows is ignored, once.

- An absolute path (`/usr/share/zoneinfo/Asia/Tokyo`) is a TZif file. It must be a regular file of
  at most 1 MiB that parses as TZif. Its name is the part after the last `zoneinfo/` when that part
  is a valid zone name, and the whole path otherwise. A missing or non-regular file fails with
  `time.tzdata-unavailable`; a file over 1 MiB fails with `time.invalid-tzif`.
- A zone name whose zone file exists (`Europe/London`, `EST5EDT`) names that zone, as before. When a
  name is both a file and a rule, the file wins, as in glibc.
- A POSIX TZ rule (`EST5EDT,M3.2.0,M11.1.0`, `UTC+3`, `<+0330>-3:30`) is the zone. Its name is the
  rule text. A rule uses the same engine as a TZif footer: daylight saving rules apply in every year.
  `UTC+3` is three hours behind UTC, as POSIX defines it.
- Any other value fails with `time.invalid-time-zone-name`. A valid zone name with no file and no
  rule fails with `time.unknown-time-zone`.

An empty `TZ` means UTC. A `TZ` of `:` fails, where glibc uses UTC.

Without `TZ`, each platform reports its own setting. On Linux a `/etc/localtime` symbolic link names
its zone from its target. A regular-file `/etc/localtime` gives its own bytes, and its name is the
first zone file in the zoneinfo directory with identical bytes, found the way OpenJDK finds it, and
mapped to its canonical name through `tzdata.zi` when that file lists it. When no zone file matches,
the name is `/etc/localtime`. The search lists at most 4096 entries in all, directories included. A
directory that would take the count past that stops the search, and the name is `/etc/localtime`. A
zone file read here, including the packed tzdata on Android, is read under the 1 MiB limit. ADR 0005
has the details.

Once a zone is found, it is kept for the whole process.

`systemTimeZone()` returns the same zone. When the system zone cannot be found, it returns UTC
instead: a zone named `UTC` with offset zero at every instant. Use `findSystemTimeZone()` to see
the error. It fails with `time.tzdata-unavailable`, `time.invalid-time-zone-name`,
`time.unknown-time-zone`, `time.invalid-tzif` or `time.invalid-packed-tzdata`.

The `name()` of the system zone is the name the platform reports, for example `America/New_York`.
On Windows, the name is the IANA name that CLDR `windowsZones` maps the Windows zone key to, for
example `America/Los_Angeles` for `Pacific Standard Time`, not the Windows name.

## Supported range

Instants cover 0000-01-01T00:00:00Z through 9999-12-31T23:59:59Z. Local dates cover 0000-01-01
through 9999-12-31, and a zone offset can move a local date outside that range.

- `toInstant` and `startOfDay` fail with `time.invalid-date` for a local date that is not valid
  or whose year is outside 0000 to 9999. They fail with `time.instant-out-of-range` when the
  resulting instant is outside the range.
- `dateOf(instant)` returns the local date of the instant. When that local date is outside
  0000-01-01 through 9999-12-31, the result is a `CivilDate` for which `ok()` is false, because its
  month is 0. This includes an instant inside the range whose local date is outside it: 9999-12-31T23:00:00Z
  in a zone at +02:00 is 10000-01-01 locally.
- For an instant beyond the range, `offsetAt` and `timeOf` use the offset in effect at
  9999-12-31T23:59:59Z.

## Local times and ambiguity

`toInstant` takes a date, a time and an `Ambiguity`. The default is `earliest`.

| Local time | `earliest` | `latest` | `reject` |
|---|---|---|---|
| occurs once | that instant | that instant | that instant |
| skipped by a gap | `time.nonexistent-local-time` | same | same |
| repeated | the first instant | the second instant | `time.ambiguous-local-time` |

## Start of day

`startOfDay(date)` is the instant at which local midnight of `date` happens.

- Midnight occurs once: that instant.
- Midnight is repeated: the earlier of the two instants. The policy is always `earliest` here.
- Midnight is skipped by a gap: the instant the gap ends, which is the first instant of that
  date. Pacific/Apia skipped all of 2011-12-30, so `startOfDay(2011-12-30)` is
  `2011-12-30T10:00:00Z`, the same instant as `startOfDay(2011-12-31)`.

## Offsets

`offsetAt(instant)` returns the offset in whole minutes. An offset with seconds is truncated toward
zero. America/New_York used local mean time, -17762 seconds (-4:56:02), until 1883-11-18; `offsetAt`
returns -296 minutes for instants in that period.

`timeOf(instant)` returns the local time of day at minute precision, dropping the seconds.

## TZif data

`parseTzif` rejects a TZif file that has leap-second records (`leapcnt` above zero, as the `right/`
zones have) with `time.invalid-tzif`. Such a file counts leap seconds in its transition times, but
`Instant` counts POSIX seconds, so every result would be up to 27 seconds off without any error.

## Errors

| Code | When |
|---|---|
| `time.invalid-date` | the local date is not valid, or its year is outside 0000 to 9999 |
| `time.invalid-time` | the time is not between 00:00 and 23:59 |
| `time.nonexistent-local-time` | the local time is skipped by a daylight saving change |
| `time.ambiguous-local-time` | the local time is repeated and the policy is `reject` |
| `time.instant-out-of-range` | the instant is outside 0000 to 9999 UTC |
| `time.unknown-time-zone` | the name is not an IANA zone name or link |
| `time.tzdata-unavailable` | the zone data or the current zone cannot be read |
| `time.invalid-tzif` | the zone data is not valid TZif |
