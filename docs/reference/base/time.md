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

## POSIX TZ rules

The offset of an instant under a POSIX TZ rule (the zone itself, or the footer of a TZif file)
is decided by the transitions of the candidate years [y - 2, y + 1], where y is the UTC calendar
year of the instant. The window is exact: a window that drops either outer year gives different
answers (the witness tests named below).

Why the window holds. The parser limits give |L| <= 604799 seconds for the local time of a
transition (167:59:59) and |Off| <= 93599 seconds for a standard or daylight offset (the default
daylight offset is one hour above the largest standard offset), so |L - Off| <= K = 698398 seconds.
The day D(Y) of the transition in year Y is in [J(Y), J(Y + 1)], where J(Y) is the day number of
1 January of Y, so the transition instant lies within K of 86400 * D(Y). For an instant t in year
y, which is taken from the truncated division of the seconds by 86400, 86400 * (J(y) - 1) < t and
t < 86400 * J(y + 1). Every transition of year y + 2 or later is after t, because
86400 * (J(y + 2) - J(y + 1)) > K. Both transitions of year y - 2 are at or before t, because
86400 * J(y - 1) + K < 86400 * (J(y) - 1). The latest transition at or before t therefore lies in
[y - 2, y + 1], and the same bounds show that a transition equal to t lies there too.

Minimality. Dropping year y - 2 changes the offset at 2100-01-01T00:00:00Z for the rule
`AAA0BBB,J365/25,J365/27`, and dropping year y + 1 changes it at 2099-12-31T23:30:00Z for the rule
`AAA0BBB,J1/-1,J300/2`. The tests are "a transition of the year before still decides the state at
the first instant of a year" and "a transition of the year after still decides the state at the
last instant of a year" in `tests/unit/base-time-posix-tz-test.cc`.

State at a transition. `nextTransition` reports only changes of offset. The state just after a
daylight start is always daylight time. The state just after a daylight end is daylight time only
when the end instant is also a start instant of some year, which happens only for degenerate rules
such as `EST5EDT,0/0,J365/25`, where daylight time never ends; otherwise it is standard time. The
equality check uses the same window.

Calendar arithmetic. The day numbers are computed with the integer algorithms `days_from_civil`
and `civil_from_days` from Howard Hinnant, "chrono-Compatible Low-Level Date Algorithms"
(public domain, https://howardhinnant.github.io/date_algorithms.html).

Measured cost. Instruction counts from callgrind for a slice of the oracle test that converts 25,264
instants and local times of America/New_York, with zero mismatches in every run. The counts include
the std::chrono oracle, which costs the same in both builds.

| Build | Before (839fcc0) | After | Change |
|---|---|---|---|
| clang Debug | 2,777,565,009 | 1,156,823,531 | -58.4% |
| gcc -O2 with LTO | 340,307,659 | 248,669,042 (second run 249,781,367) | -26.9% |

Wall time of the oracle test, which compares every zone listed in tzdata.zi (1384 assertions). Before and after
ran alternately on a shared machine (load average 17 to 21):

| Build | Before | After |
|---|---|---|
| clang Debug | 146.4 s, 132.6 s | 60.4 s, 57.2 s |
| gcc Release | 8.63 s, 8.91 s | 7.06 s, 7.39 s |

The clang ASan and UBSan build of the oracle test takes 190.8 s after the change.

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
