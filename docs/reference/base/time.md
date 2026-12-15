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
An unknown name fails with `time.unknown-time-zone`.

- `name()` returns the name the zone was looked up by. `findTimeZone("US/Eastern")` reports
  `US/Eastern`, not `America/New_York`. A link has the same offsets as its target.
- Looking up the same name again returns the same object. Zone objects live for the whole process.
- `systemTimeZone()` returns the zone the runtime reports as current. Its `name()` is that zone's name.
- `nacar::test::FixedZone` has a constant offset, clamped to -23:59 through +23:59. Its name is
  `UTC` for a zero offset, otherwise `UTC+HH:MM` or `UTC-HH:MM`.

### When the tz database cannot be read

The C++ runtime then falls back to a database that contains only UTC. Real zone names fail with
`time.unknown-time-zone`, and the runtime does not report the failure, so that error is the only
sign of it.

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
