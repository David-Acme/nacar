# 0007. Locale: one port, one platform formatter per platform

Status: Proposed, 2026-12-15. Draft from spike S8 (`docs/spikes/s8-locale.md`).
The owner accepts or changes it. Time zones are decided in 0005.

## Context

- The locale port formats user-facing dates, times, numbers, Money, percent and
  lists (proposal §7.6). Plural rules belong to another branch.
- nacar does not bundle ICU. Each platform supplies its own formatter:
  - Linux: a system ICU loaded with `dlopen`. ICU's C symbols carry a version
    suffix (`udat_open_78`), so the suffix is probed at run time.
  - Windows: the `icu.dll` C API (Windows 10 1903 and later), with plain names
    loaded through `LoadLibraryExW` from System32. The MSVC STL reads its time
    zone data the same way (ADR 0005).
  - Apple: CoreFoundation `CFDateFormatter` and `CFNumberFormatter`. CoreFoundation
    has no list formatter; Foundation's `NSListFormatter` is Objective-C.
  - Android: `android.icu` through JNI. The NDK's ICU4C is in `libicu.so` only from
    API 31, and its headers lack `udat`, `unum`, `uplrules`, `ulistformatter`,
    `udatpg`, `ucal` and `ucurr`. The project's minSdk is 29, so the NDK ICU
    cannot be used.
- Measured on Linux with ICU 78.3 (AMD Ryzen 7 5825U, Arch Linux, kernel
  6.18.63): loading ICU takes 0.97 ms (median of 11 runs); the first date format
  takes 4.4 ms; a call that builds its formatter spends about 170 µs in the pattern
  generator and 17 µs in `udat_open`, while formatting takes about 1 µs. See the
  spike document for every run.
- Output depends on the ICU version. The Spanish (Peru) percent of 0.2534 is `25%`
  under ICU 78.3 and `25 %` under ICU 72.1 (Wine). Exact strings differ between
  ICU versions.
- Wine 11.23's `icu.dll` (ICU 72.1, tzdata 2022g) answers the `udat`, `unum` and
  `ucal` calls that the spike and the MSVC STL make. Wine bug 53354 says these are
  stubs; that does not hold for Wine 11.23. ADR 0005 repeats the stub claim.
  **These measurements contradict that sentence in 0005. The owner decides whether
  to amend it. This ADR does not change 0005.**
- The Babel oracle (CLDR 49) and ICU 78.3 (CLDR 48.2) match exactly on 65 of 97
  cases, match after digit and separator mapping on 12 more, are not comparable on
  13, and differ on 7 (6 currency spacing, 1 Hindi list). Babel is a useful check,
  not an authority.

## Decision

1. Port shape. A platform-neutral header `nacar/base/locale/locale.hxx` declares
   `Locale`, `DecimalValue`, the request structs (`DateTimeRequest`,
   `InstantRequest`, `NumberRequest`, `MoneyRequest`, `ListRequest`) and
   `LocaleFormatter`. The public header has no ICU, CoreFoundation or JNI types.
   Failures are `Result` values from `nacar::locale_errors`. `tr()` gets its
   formatting only through `LocaleFormatter`, never from a backend.
2. Backends. Each platform has one file behind a private `LocaleBackend` interface,
   named `locale-<platform>.cc`:
   - Linux: `dlopen` of `libicuuc.so.N` and `libicui18n.so.N` for N from 99 down
     to 58. The version is probed through `u_getVersion_N`. Unversioned names are
     tried last.
   - Windows: `LoadLibraryExW(L"icu.dll", ..., LOAD_LIBRARY_SEARCH_SYSTEM32)`, with
     plain function names.
   - Apple: dates through `CFDateFormatterCreateDateFormatFromTemplate`, numbers and
     percent through `CFNumberFormatter`. Lists need an Objective-C++ file that
     uses `NSListFormatter`.
   - Android: `android.icu` through JNI (`DateFormat.getInstanceForSkeleton`,
     `NumberFormat`, `ListFormatter`), with `java.math.BigDecimal` for exact
     decimals.
3. Fallback. `openSystemLocaleFormatter()` returns `BACKEND_UNAVAILABLE` when no
   system formatter can be loaded. The caller chooses `openInvariantLocaleFormatter()`
   explicitly. The invariant backend writes ISO dates, ASCII digits and `,`/`.`
   separators, and refuses to round (`UNROUNDED_VALUE`).
4. Instants. `formatInstant` converts the instant with nacar's `TimeZone` (ADR
   0005), then formats the wall-clock fields in UTC through the backend. ICU never
   does zone arithmetic. Zone names and seconds are rejected.
5. Threads and caching. A `LocaleFormatter` is not thread-safe, so each thread
   owns one. It caches backend objects per locale and skeleton or style, because
   construction costs about 170 µs and formatting about 1 µs.
6. Rounding and digits. Half-even rounding is requested explicitly where the API
   allows it (CoreFoundation and Android). ICU's default is also half-even. Currency
   digits come from nacar's currency table, not from the platform.
7. Exact decimals. Linux (`unum_formatDecimal`) and Android (`BigDecimal`) keep
   every digit. CoreFoundation takes a binary `CFNumber`, so an Apple backend
   loses exactness beyond the precision of a double. See the decision for the
   owner below.

## Consequences

- Output varies with each platform's ICU or CLDR version. Tests check structure and
  key facts across versions. Exact-text tests run only against one pinned version
  on one platform.
- Each new platform backend is one file plus the shared self check. Windows, Apple
  and Android cannot be exercised on this Linux machine; the Wine run covers only
  the Windows code path on Linux.
- Wine 11.23 `icu.dll` can serve as a Linux CI job for the Windows backend. It is
  not a Windows runner, and it carries tzdata from 2022.
- Apple lists need Objective-C++, and Apple exact decimals need `NSDecimalNumber`.
  Both are unproven.
- The spike code stays on its branch and is never merged. Production code starts
  from the proven interface and the Linux backend.

Before acceptance, CI must prove:

1. Linux: the self check passes with a system ICU present, probed for at least two
   major versions (only 78.3 is installed system-wide on the development machine, so
   a second version needs another runner or container), and fails cleanly with no ICU
   (`BACKEND_UNAVAILABLE`, then the invariant fallback).
2. Windows: the self check passes on a Windows runner against the system `icu.dll`,
   and logs the version from `u_getVersion`.
3. Wine (optional Linux job): the Windows backend passes against Wine's `icu.dll`.
4. Apple: a macOS runner builds `locale-apple.cc` and runs the self check. The
   percent multiplier and the template behaviour are settled by tests on the
   runner, not by the headers.
5. Android: an NDK build and an `android.icu` run on an emulator or device at the
   project's minSdk. The android.icu floor is API 24 per the Android guide.
6. Oracle: the Babel comparison runs as a report, and its mismatches are read, not
   failed on, because the CLDR versions differ.
7. Performance: the startup and per-call numbers are measured again on CI hardware,
   including the cached path.

Decisions for the owner (not made in this draft):

- Amend ADR 0005's sentence that Wine only stubs `icu.dll`. These measurements
  contradict it for Wine 11.23.
- Apple exact decimals: `NSDecimalNumber` (Objective-C++) or a restricted
  `DecimalValue` range.
- Whether the invariant fallback is acceptable to ship, or whether a missing ICU
  should block a user-facing screen.

## Sources

- Unicode blog, ICU 78.2 and CLDR 48.1: https://blog.unicode.org/2026/01/unicode-icu-782-and-cldr-481-released.html
- Unicode blog, ICU 78.3 and CLDR 48.2: http://blog.unicode.org/2026/03/unicode-icu-783-and-cldr-482-released.html
- ICU symbol renaming (`urename.h`): https://github.com/unicode-org/icu/blob/main/icu4c/source/common/unicode/urename.h
- Microsoft, ICU on Windows: https://learn.microsoft.com/en-us/windows/win32/intl/international-components-for-unicode--icu-
- MSVC STL `tzdb.cpp` (plain ICU names, `LoadLibraryExW(L"icu.dll")`): https://raw.githubusercontent.com/microsoft/STL/main/stl/src/tzdb.cpp
- Wine bug 53354 (claimed ICU stubs; not reproduced for Wine 11.23): https://bugs.winehq.org/show_bug.cgi?id=53354
- Android internationalization guide: https://developer.android.com/guide/topics/resources/internationalization
- NDK ICU4C reference: https://developer.android.com/ndk/reference/group/i-c-u4-c
- android.icu `DateFormat`: https://developer.android.com/reference/android/icu/text/DateFormat
- android.icu `NumberFormat`: https://developer.android.com/reference/android/icu/text/NumberFormat
- android.icu `ListFormatter`: https://developer.android.com/reference/android/icu/text/ListFormatter
- CoreFoundation `CFDateFormatter.h` (mirror): https://github.com/opensource-apple/CF/blob/master/CFDateFormatter.h
- CoreFoundation `CFNumberFormatter.h` (mirror): https://github.com/opensource-apple/CF/blob/master/CFNumberFormatter.h
- Apple, `CFDateFormatter` (title only returned to the fetch tool; availability not verified): https://developer.apple.com/documentation/corefoundation/cfdateformatter
- Foundation `NSListFormatter.h` in the iPhoneOS 13.0 SDK (third-party mirror; availability macOS 10.15, iOS 13.0): https://github.com/xybp888/iOS-SDKs/blob/master/iPhoneOS13.0.sdk/System/Library/Frameworks/Foundation.framework/Headers/NSListFormatter.h
- ADR 0005 (repo): `docs/decisions/0005-time-zones-per-platform.md`
