# Spike S8: locale formatting port

Branch `spike-s8-locale`, id `s8-locale`, ADR draft `docs/decisions/0007-locale-ports-per-platform.md`.
Code: `spikes/s8-locale/` (standalone CMake project, never merged into the root build).

## Question

Which port shape and per-platform backends should nacar use for user-facing
formatting (dates, times, numbers, Money, percent, lists), with each platform's
own formatter and no bundled ICU? Plural rules are out of scope (branch
`plurals`).

Backends in scope: Linux system ICU (dlopen with version-suffix probing),
Windows `icu.dll` (C API), Apple CoreFoundation formatters, Android `android.icu`
through JNI. Open points: the missing-ICU fallback, the cost of loading ICU, and
what CI must prove.

## Method

1. Port interface in C++20 with no ICU, CF or JNI types in the public header
   (`spikes/s8-locale/include/nacar/base/locale/`).
2. Linux backend: `dlopen` of `libicuuc.so.N` / `libicui18n.so.N` for N in
   58..99, the symbols resolved with the suffix `_N` (`udat_open_N`). Checked by
   `s8-locale-selfcheck` and compared with two oracles:
   - the same ICU 78.3 build through `s8-locale-cases` (97 keys: 6 locales,
     date skeletons, numbers, percent, money in 6 currencies, lists, one
     instant);
   - Babel 2.19.0 (CLDR 49) in a venv inside the worktree, through
     `tools/babel-oracle.py`. `tools/compare-oracle.py` classifies each key as
     exact, equal after digit and separator mapping, not comparable, or
     mismatch.
3. Windows: compile-check of the `icu.dll` backend with llvm-mingw, then a run
   under Wine 11.23 (headless), plus a probe of the functions MSVC STL uses.
4. Apple and Android: backend sketches under `spikes/s8-locale/sketch/`, not
   built. APIs cited from primary sources, with the limits stated.
5. Costs: `s8-locale-bench` in three modes (`startup`, `calls`, `raw`). Every
   number is the median of N runs, with min to max as the spread.

## Machine and versions

Captured with the commands below into `build/scratch-s8-locale/environment.txt`
(not committed; regenerate with these commands).

```
lscpu | grep -E '^(Model name|CPU\(s\)|Thread|Core|Socket|L3|Architecture)'
free -h | head -2
uname -r
lspci | grep -i 'vga'
ls /sys/class/drm
gcc --version | head -1; clang --version | head -1; cmake --version | head -1
conan --version; python3 --version
pacman -Q icu
build/scratch-s8-locale/venv/bin/python -c "import babel; print('babel', babel.__version__)"
wine --version   # ~/.local/share/nacar-toolchains/wine-11.23-amd64-wow64/bin/wine
```

Output:

```
Architecture:                            x86_64
CPU(s):                                  16
Model name:                              AMD Ryzen 7 5825U with Radeon Graphics
Thread(s) per core:                      2
Core(s) per socket:                      8
Socket(s):                               1
L3 cache:                                16 MiB (1 instance)
               total        used        free      shared  buff/cache   available
Mem:            30Gi        17Gi       2.6Gi       2.2Gi        12Gi        12Gi
6.18.63-2-lts
03:00.0 VGA compatible controller: Advanced Micro Devices, Inc. [AMD/ATI] Barcelo (rev c1)
card1 card1-DP-1 card1-eDP-1 card1-HDMI-A-1 renderD128
gcc (GCC) 16.2.1 20260810
clang version 23.1.5
cmake version 3.31.6
Conan version 2.30.0
Python 3.14.10
icu 78.3-1
babel 2.19.0
wine-11.23
```

The GPU was identified from `lspci` and `/sys/class/drm` only. `vulkaninfo` and
`glxinfo` were not run, since the spike needs no display.

Other tools: llvm-mingw 20261202 (`~/.local/share/nacar-toolchains/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64`),
Conan 2.30.0 with `tl-expected/1.2.0`. ICU 78.3 reports tzdata `2026a`
(see section 4). Wine 11.23 `icu.dll` reports ICU `72.1.0.3` and tzdata `2022g`.

## Clean-folder build (reproducibility)

Run through `~/.local/bin/nacar-capped`, with `DISPLAY` and `WAYLAND_DISPLAY` unset:

```
conan install spikes/s8-locale --output-folder=build/scratch-s8-locale/conan-clean --build=missing -s build_type=Release
cmake -S spikes/s8-locale -B build/scratch-s8-locale/build-clean -DCMAKE_TOOLCHAIN_FILE=$PWD/build/scratch-s8-locale/conan-clean/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/scratch-s8-locale/build-clean -j 2
build/scratch-s8-locale/build-clean/s8-locale-selfcheck
```

Result: `conan` exit 0 (`Install finished successfully`), configure exit 0,
build exit 0 with 0 lines matching `warning` (`-Wall -Wextra`), selfcheck exit 0
with 67 `ok` lines and `failures: 0`.

## Results

### 1. Port shape (verified by build and selfcheck)

- `Locale{tag}`, validated by `parseLocale` (BCP 47 without extensions).
- `DecimalValue{mantissa, scale}` for exact decimals; `decimalText` renders it
  without a binary double.
- Request structs with 3 or more fields: `DateTimeRequest`, `InstantRequest`,
  `NumberRequest`, `MoneyRequest`, `ListRequest`.
- `LocaleFormatter` (pimpl over `LocaleBackend`): `formatDateTime`,
  `formatInstant`, `formatNumber`, `formatPercent`, `formatMoney`, `formatList`.
- Errors: `nacar::locale_errors` (`INVALID_TAG`, `UNSUPPORTED_SKELETON`,
  `INVALID_DIGITS`, `INVALID_DECIMAL`, `INVALID_CALENDAR_VALUE`,
  `BACKEND_UNAVAILABLE`, `FORMAT_FAILED`, `UNROUNDED_VALUE`).
- `formatInstant` converts the instant with nacar's `TimeZone` (ADR 0005), then
  passes wall-clock fields to the backend. ICU never does zone arithmetic.
  Zone names and seconds are rejected, because `CivilTime` has minute precision.
- How it sits behind `tr()`: `tr()` takes the active `LocaleFormatter` from the
  locale port and never calls a backend directly. Plural selection comes later
  from the plural port. This spike does not implement it.

Selfcheck (Linux, ICU 78.3): 67 `ok` lines, `failures: 0`. It covers tags,
`decimalText`, skeletons, invariant outputs, rounding refusal, percent, money,
lists, the instant path with a fixed-offset zone, error codes, missing-ICU
fallback, and real ICU calls (en-US `Dec 15, 2026`; half-even `1234.565` to
`1234.56`; JPY digits; lists; time-only skeleton).

### 2. Linux backend against two oracles

`s8-locale-cases` on ICU 78.3:

```
build/scratch-s8-locale/build/s8-locale-cases > build/scratch-s8-locale/cases-icu.tsv
```

Babel 2.19.0 (CLDR 49), via `tools/babel-oracle.py` in the venv, then:

```
python3 spikes/s8-locale/tools/compare-oracle.py build/scratch-s8-locale/cases-icu.tsv build/scratch-s8-locale/babel.tsv
```

Summary line, then the mismatch and not-comparable lines regrouped, from
`build/scratch-s8-locale/oracle-linux-icu78.txt` (the file lists every key in order):

```
keys=97 exact=65 equal-after-digit-and-separator-mapping=12 not-comparable=13 mismatch=7
MISMATCH money|en-US|PEN
MISMATCH money|en-US|BHD
MISMATCH money|hi-IN|PEN
MISMATCH money|hi-IN|BHD
MISMATCH list-and|hi-IN
MISMATCH money|ja-JP|PEN
MISMATCH money|ja-JP|BHD
NOT-COMPARABLE date|en-US|yMMMMEEEEd
NOT-COMPARABLE date|en-US|yMMMdHm
NOT-COMPARABLE date|es-PE|yMMMMEEEEd
NOT-COMPARABLE date|es-PE|yMMMdHm
NOT-COMPARABLE date|de-DE|yMMMMEEEEd
NOT-COMPARABLE date|de-DE|yMMMdHm
NOT-COMPARABLE date|ar-EG|yMMMMEEEEd
NOT-COMPARABLE date|ar-EG|yMMMdHm
NOT-COMPARABLE date|hi-IN|yMMMMEEEEd
NOT-COMPARABLE date|hi-IN|yMMMdHm
NOT-COMPARABLE date|ja-JP|yMMMMEEEEd
NOT-COMPARABLE date|ja-JP|yMMMdHm
NOT-COMPARABLE instant|es-PE|yMMMdHm
```

Interpretation:

- The 6 money mismatches are currency spacing. ICU puts U+00A0 between an
  alphabetic code and the number (`PEN 1,234.50`); Babel does not implement
  CLDR currencySpacing for alphabetic codes. The ICU output follows CLDR.
  The byte value 0xA0 was checked in the ICU output. The Babel side was not
  checked beyond this comparison.
- `list-and|hi-IN` (`Ana, Luis, और Marta` in ICU, `Ana, Luis और Marta` in
  Babel) is attributed to the CLDR 48.2 vs 49 gap. **This attribution is not
  verified.**
- The `NOT-COMPARABLE` keys are the skeletons `yMMMMEEEEd` and `yMMMdHm`, which
  Babel's `format_skeleton(fuzzy=False)` does not resolve. They are not compared.

Versions: ICU 78.3 ships CLDR 48.2 (Unicode blog, see Sources). Babel 2.19.0
ships CLDR 49. Differences are expected in both directions. Babel 2.18.0 is
CLDR 47, so it was not used.

### 3. Wine `icu.dll` and the Windows backend

Compile-check (llvm-mingw, `-std=c++20 -Wall -Wextra -fno-exceptions -fno-rtti -c`)
of `locale.cc`, `locale-invariant.cc`, `locale-icu.cc` and `locale-windows.cc`:
exit 0 each. `locale-windows.o` imports `LoadLibraryExW`, `GetProcAddress`,
`FreeLibrary` and `GetLastError` from `kernel32`.

Probe under headless Wine 11.23 (`tools/wine-icu-probe.cc`, linked `-static` so
that it does not import `libc++.dll`):

```
env -u DISPLAY -u WAYLAND_DISPLAY WINEPREFIX=$PWD/build/scratch-s8-locale/wineprefix WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=d;winemenubuilder.exe=d" ~/.local/bin/nacar-capped <wine> build/scratch-s8-locale/mingw/wine-icu-probe.exe
```

Raw output (`wine-probe.out`):

```
LoadLibraryExW(icu.dll) module=ok error=0
GetProcAddress u_getVersion=found udat_open=found udat_open_78=missing
u_getVersion=72.1.0.3
udat_open call...
udat_open status=-128 handle=non-null
udat_format call...
udat_format status=0 length=16 text="2026-12-15 09:05"
unum_open call...
unum_open status=-127
unum_formatDecimal call...
unum_formatDecimal status=0 length=13 text="1,234,567.891"
```

The `-128` and `-127` statuses are ICU warnings (fallback locale data and default
pattern), and the backend treats only `status > 0` as failure.

Full backend under Wine (`s8-locale-selfcheck.exe`, same flags): `failures: 2`.
Both failures are expected, because the Windows loader ignores the
`SystemLibraryNames` argument (the name is fixed to `icu.dll`) and the tests
assume a missing library:

```
FAIL missing ICU library reports backend-unavailable
FAIL the caller falls back to the invariant formatter
```

All other checks pass, including the en-US date under ICU 72.1.

`s8-locale-cases.exe` under Wine (ICU 72.1) against the same Babel output:
`keys=97 exact=64 equal-after-digit-and-separator-mapping=12 not-comparable=13 mismatch=8`.
Compared with the Linux ICU 78.3 run, one line differs:

```
24c24
< percent|es-PE|0.2534	25%
---
> percent|es-PE|0.2534	25 %
```

Output depends on the ICU version. Exact strings must not be pinned across ICU
versions.

### 4. Does Wine's `icu.dll` work? (research and verification)

Claim to check: Wine bug 53354 reports stub functions in Wine's ICU
(`bugs.winehq.org/show_bug.cgi?id=53354`, opened 2022-07-15, status
UNCONFIRMED, last comment 2025-12-09). ADR 0005 repeats it ("which Wine only
stubs").

Measured on Wine 11.23:

- Exports (`llvm-readobj --coff-exports` on
  `~/.local/share/nacar-toolchains/wine-11.23-amd64-wow64/lib/wine/x86_64-windows/icu.dll`):
  1059 names, including 33 `udat_*`, 31 `unum_*` and 47 `ucal_*`.
- Real calls succeed: the `udat` and `unum` calls above, and the `ucal` calls
  below, which are the ones MSVC STL uses for time zones.

```
ucal=found ucal_setMillis=found ucal_get=found ucal_getTZDataVersion=found
ucal_getTZDataVersion status=0 version=2022g
America/New_York ucal_open status=0 handle=non-null
America/New_York year=2026 hourOfDay=8 zoneOffsetMs=-18000000 dstOffsetMs=3600000 status=0
America/Lima ucal_open status=0 handle=non-null
America/Lima year=2026 hourOfDay=4 zoneOffsetMs=-18000000 dstOffsetMs=0 status=0
```

New York at 2026-07-15 12:00 UTC gives 08:00 EDT, with the DST offset set.
Lima at 2026-12-15 09:05 UTC gives 04:05 local. The probe's first version used
`Europe/Lima`; ICU fell back to UTC (offset 0), which was a probe mistake that
the output exposed. It was fixed to `America/Lima` before this output.

Source of the MSVC STL names: `https://raw.githubusercontent.com/microsoft/STL/main/stl/src/tzdb.cpp`
(`LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)`, `GetProcAddress`
on `ucal_close`, `ucal_get`, `ucal_getCanonicalTimeZoneID`,
`ucal_getDefaultTimeZone`, `ucal_getTimeZoneDisplayName`,
`ucal_getTimeZoneTransitionDate`, `ucal_getTZDataVersion`, `ucal_open`,
`ucal_openTimeZoneIDEnumeration`, `ucal_setMillis`; plain names, no suffix).

Conclusion: the stub claim does **not** hold for Wine 11.23 on the functions
tested. Wine's `icu.dll` is a working ICU 72.1 with old tzdata (2022g). The
tzdata lag claim in ADR 0005 is confirmed (2022g against 2026a on Linux ICU 78.3).
**The "Wine only stubs it" sentence in ADR 0005 is contradicted by these
measurements.** The auditor corrected ADR 0005 on 2026-12-15 after
reproducing the probe; the decision there stands, because the data still lags.

Limits: only Wine 11.23 on Linux was tested. Real Windows `icu.dll` was not
tested. The 1059 exports were not each called.

### 5. Apple and Android sketches (not built)

Files: `spikes/s8-locale/sketch/locale-apple.cc`, `spikes/s8-locale/sketch/locale-android.cc`.
Nothing in them is compiled or run. There is no Apple SDK here. The Android
side was checked against the local NDK (below), but not built.

Apple API calls used (CoreFoundation headers, mirror of `opensource-apple/CF`):

- Dates: `CFDateFormatterCreateDateFormatFromTemplate`, `CFDateFormatterCreate`,
  `CFDateFormatterSetFormat`, `CFDateFormatterSetProperty` with
  `kCFDateFormatterTimeZone`, `CFGregorianDateGetAbsoluteTime`,
  `CFDateFormatterCreateStringWithAbsoluteTime`.
- Numbers: `CFNumberFormatterCreate` with `kCFNumberFormatterDecimalStyle`,
  `kCFNumberFormatterPercentStyle` or `kCFNumberFormatterCurrencyStyle`;
  properties `kCFNumberFormatterMinFractionDigits`,
  `kCFNumberFormatterMaxFractionDigits`, `kCFNumberFormatterUseGroupingSeparator`,
  `kCFNumberFormatterRoundingMode` (`kCFNumberFormatterRoundHalfEven`),
  `kCFNumberFormatterCurrencyCode`; `CFNumberFormatterCreateStringWithNumber`.
- Lists: CoreFoundation has none. Foundation `NSListFormatter` (Swift
  `ListFormatter`) is `API_AVAILABLE(macos(10.15), ios(13.0), watchos(6.0), tvos(13.0))`
  per the SDK header mirror. It is an Objective-C class, so the Apple backend would
  need an Objective-C++ file for lists. The sketch returns `BACKEND_UNAVAILABLE`.

Limits found from the headers:

- CF formatters are documented as not thread-safe ("CFNumberFormatters are not
  thread-safe. Do not use one from multiple threads!", same for CFDateFormatter).
- `CFNumberFormatterCreateStringWithNumber` takes a binary `CFNumber`. Exact
  decimals wider than a binary double are not representable, so the sketch's
  `asDouble` loses precision. Fixing this needs `NSDecimalNumber` with
  `NSNumberFormatter`, which is Objective-C and was not researched further.
- Whether a percent-style CF formatter multiplies by 100 was not verified on
  hardware.
- Whether `CFDateFormatterCreateDateFormatFromTemplate` returns NULL for an
  unsupported skeleton was not verified.
- `developer.apple.com` pages returned only the title to the fetch tool, so
  availability was taken from the header mirror. Not verified against the official
  page.

Android API calls used (android.icu, Java API docs on developer.android.com):

- `android.icu.text.DateFormat.getInstanceForSkeleton(String, Locale)`;
  `setTimeZone(TimeZone)`; `format(Date)`.
- `android.icu.text.NumberFormat.getNumberInstance(Locale)` (not re-checked on
  the docs page), `getPercentInstance(Locale)`, `getCurrencyInstance(Locale)`,
  `setCurrency(Currency)`, `setMinimumFractionDigits(int)`,
  `setMaximumFractionDigits(int)`, `setGroupingUsed(boolean)`,
  `setRoundingMode(int)`, `format(BigDecimal)`. The NumberFormat page says
  "Number formats are generally not synchronized."
- `android.icu.text.ListFormatter.getInstance(Locale, Type, Width)`,
  `format(Object...)`; nested `Type` and `Width` enums.
- `java.math.BigDecimal(String)` for exact decimals, so the Android path does not
  lose precision.
- `android.icu` availability: API 24 (Android 7.0), per the Android
  internationalization guide.

NDK checks (`~/Android/Sdk/ndk/30.0.16248370`, sysroot
`toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr`):

```
ls $S/include/unicode | grep -E '^(udat|unum|uplrules|ulistformatter|udatpg|ucal|ucurr|uloc|ustring)\.h$'
  -> uloc.h ustring.h
ls $S/lib/x86_64-linux-android/*/libicu.so
  -> 31 through 37 only (no API 29 entry)
llvm-nm -D --defined-only $S/lib/x86_64-linux-android/31/libicu.so | awk '{print $3}' | grep -c '^u'
  -> 270
... | grep -E '^(udat|unum|uplrules|ulistfmt|udatpg|ucal)' | wc -l
  -> 0
```

So the NDK's ICU4C is unusable at minSdk 29, as the brief said.

### 6. Costs (measured on the hardware above)

Build used: `build/scratch-s8-locale/build/` (Release, Conan `tl-expected`). Command
prefix for all runs: `env -u DISPLAY -u WAYLAND_DISPLAY ~/.local/bin/nacar-capped`.
Warm page cache. Each `startup` run is a fresh process.

Startup: `build/scratch-s8-locale/build/s8-locale-bench startup`, run 11 times, output
concatenated into `startup.txt`. Raw output:

```
load_us=917.922000 first_date_us=4147.767000 first_number_us=58.499000 rss_before_kb=3844 rss_after_load_kb=8052 rss_after_first_kb=13440 hwm_kb=13440 check=32
load_us=999.795000 first_date_us=4279.352000 first_number_us=59.301000 rss_before_kb=3852 rss_after_load_kb=8056 rss_after_first_kb=13440 hwm_kb=13440 check=32
load_us=946.585000 first_date_us=4260.457000 first_number_us=58.249000 rss_before_kb=3852 rss_after_load_kb=8052 rss_after_first_kb=13440 hwm_kb=13440 check=32
load_us=958.047000 first_date_us=4567.780000 first_number_us=60.383000 rss_before_kb=3852 rss_after_load_kb=8036 rss_after_first_kb=13440 hwm_kb=13440 check=32
load_us=971.682000 first_date_us=4256.199000 first_number_us=58.760000 rss_before_kb=3848 rss_after_load_kb=8036 rss_after_first_kb=13436 hwm_kb=13436 check=32
load_us=970.670000 first_date_us=4408.674000 first_number_us=73.627000 rss_before_kb=3828 rss_after_load_kb=8068 rss_after_first_kb=13452 hwm_kb=13452 check=32
load_us=978.966000 first_date_us=4695.138000 first_number_us=60.733000 rss_before_kb=3852 rss_after_load_kb=8056 rss_after_first_kb=13440 hwm_kb=13440 check=32
load_us=997.761000 first_date_us=4330.698000 first_number_us=59.721000 rss_before_kb=3848 rss_after_load_kb=8036 rss_after_first_kb=13436 hwm_kb=13436 check=32
load_us=971.311000 first_date_us=4394.627000 first_number_us=61.996000 rss_before_kb=3852 rss_after_load_kb=8052 rss_after_first_kb=13440 hwm_kb=13440 check=32
load_us=1181.413000 first_date_us=4395.760000 first_number_us=58.960000 rss_before_kb=3748 rss_after_load_kb=7988 rss_after_first_kb=13372 hwm_kb=13372 check=32
load_us=954.851000 first_date_us=4408.333000 first_number_us=80.290000 rss_before_kb=3852 rss_after_load_kb=8052 rss_after_first_kb=13440 hwm_kb=13440 check=32
```

| Metric | Median (n=11) | Min to max |
|---|---|---|
| `load_us` (dlopen and symbol binding) | 971.3 us | 917.9 to 1181.4 |
| `first_date_us` (first date format, includes ICU data loading) | 4394.6 us | 4147.8 to 4695.1 |
| `first_number_us` | 59.7 us | 58.2 to 80.3 |
| RSS before load | 3852 kB | 3748 to 3852 |
| RSS after load | 8052 kB | 7988 to 8068 |
| RSS after first format (high-water mark, same) | 13440 kB | 13372 to 13452 |

Per-call port cost: `s8-locale-bench calls`, 5 repeats of 20000 calls each.
Raw output (`calls.txt`):

```
port_date_ns=261852.433050
port_number_ns=10892.153600
port_money_ns=39444.821050
port_list_ns=1294.264100
port_date_ns=252925.982800
port_number_ns=9627.075550
port_money_ns=42068.581050
port_list_ns=1225.756850
port_date_ns=227020.183100
port_number_ns=9663.536200
port_money_ns=35524.996900
port_list_ns=1270.512350
port_date_ns=216141.037950
port_number_ns=8726.947300
port_money_ns=32583.827700
port_list_ns=1067.132000
port_date_ns=247085.371650
port_number_ns=9088.475750
port_money_ns=32416.871650
port_list_ns=1097.188600
sink=6100000
```

| Call | Median (n=5) ns | Min to max ns |
|---|---|---|
| `port_date` | 247085 | 216141 to 261852 |
| `port_number` | 9627 | 8727 to 10892 |
| `port_money` | 35525 | 32417 to 42069 |
| `port_list` | 1226 | 1067 to 1294 |

Raw ICU, to see where the time goes: `s8-locale-bench raw`, 5 repeats. Raw
output (`raw.txt`):

```
raw_date_format_only_ns=930.191050
raw_number_format_only_ns=728.637650
raw_generator_open_ns=173208.737000
raw_date_open_ns=17606.982000
raw_date_format_only_ns=987.011100
raw_number_format_only_ns=737.147050
raw_generator_open_ns=169275.880000
raw_date_open_ns=17034.115000
raw_date_format_only_ns=968.973900
raw_number_format_only_ns=729.097450
raw_generator_open_ns=160833.683000
raw_date_open_ns=16615.633000
raw_date_format_only_ns=949.174950
raw_number_format_only_ns=722.853850
raw_generator_open_ns=159575.818000
raw_date_open_ns=16748.711000
raw_date_format_only_ns=1333.722300
raw_number_format_only_ns=744.665000
raw_generator_open_ns=175492.156000
raw_date_open_ns=17466.050000
sink=3275000
```

| Raw ICU call | Median (n=5) ns | Min to max ns |
|---|---|---|
| date format only | 969 | 930 to 1334 |
| number format only | 729 | 723 to 745 |
| `udatpg_open` + `getBestPattern` + close | 169276 | 159576 to 175492 |
| `udat_open` (pattern) | 17034 | 16616 to 17607 |

Reading: a call that builds its formatter spends about 170 us in the pattern
generator and about 17 us in `udat_open`. Formatting itself is about 1 us. The
port should cache formatters per (locale, skeleton or style) inside each
`LocaleFormatter`. The current `calls` numbers are the uncached worst case.

Memory: loading ICU adds about 4.2 MB RSS (3.8 to 8.0 MB). The first date format
adds about 5.4 MB more (to 13.4 MB). These are RSS values from `/proc/self/status`.

### 7. Not measured, and why

- **Cold page cache**: needs root (`drop_caches`). Only warm runs were made.
- **Windows, Apple and Android performance**: no toolchain or device here for
  the Apple and Android backends. Windows was run only under Wine, so its times
  are not Windows times.
- **Real Windows `icu.dll`**: only Wine 11.23 was run.
- **Apple and Android builds and runs**: no Apple SDK; the NDK build needs a
  device or emulator. The emulator `emulator-5580` was not used, because the
  brief does not allow it.
- **Display, vsync, idle power**: not relevant to this spike and needs a display.
- **Thread safety under load**: not tested. Documented ICU and Java behaviour only.
- **Other platforms in the same CI matrix**: not run.

## Recommendation

See `docs/decisions/0007-locale-ports-per-platform.md` (Status: Proposed). In short:

- Port shape: as in section 1. No ICU, CF or JNI types in the public header.
- Backends: Linux dlopen with suffix probing (58..99), Windows `icu.dll`
  with plain names via `LoadLibraryExW` (Windows 10 1903+), Apple CoreFoundation
  (lists need Objective-C++ `NSListFormatter`), Android JNI to `android.icu`
  (not the NDK ICU4C, which starts at API 31 and lacks the formatter headers).
- Fallback: `openSystemLocaleFormatter` returns `BACKEND_UNAVAILABLE` when no ICU
  is found. The caller opts into the invariant formatter explicitly.
- Cache formatters per locale and skeleton. Do not share a formatter across threads.
- CI must prove: exact strings are version-dependent, so CI pins a version or
  asserts structure, not exact text, across ICU versions. Each backend runs the
  selfcheck on its own platform. Apple and Android need real builds before
  acceptance.

## Judgment calls

1. Missing-ICU fallback: strict open that fails with `BACKEND_UNAVAILABLE`, then
   an explicit invariant formatter that refuses to round (`UNROUNDED_VALUE`).
2. Windows loader ignores the `SystemLibraryNames` argument. The 2 failures under
   Wine are the test of that choice and are left as they are.
3. Zone names and seconds are rejected in `CivilTime`-based requests (minute
   precision). Instants are converted by nacar's TimeZone (ADR 0005) before ICU
   sees them.
4. BCP 47 without extensions. The ICU locale id is the tag with `-` replaced by
   `_`. Extensions would need `uloc_forLanguageTag`.
5. Rounding is ICU's default (half-even). Currency digits come from nacar's table,
   not from ICU.
6. Plural rules are not implemented (another branch). Lists are included, although
   the brief listed them only as a formatting case.
7. Oracle versions: Babel 2.19.0 (CLDR 49) against ICU 78.3 (CLDR 48.2). The
   mismatches are attributed, not proven, as explained in section 2.
8. The Babel comparison does not cover the `yMMMMEEEEd` and `yMMMdHm` skeletons.
   They are reported as not comparable rather than dropped.

## Commits

- `de4160d` feat(locale): spike the locale port with a dlopen ICU backend
- `4ec90af` feat(locale): add the icu.dll backend and the Wine ICU probe
- `83fe920` feat(locale): probe ucal under Wine for the time zone path
- `4fad90b` feat(locale): sketch the Apple and Android backends
- The spike document and the ADR draft: the last commit on the branch (`git log -1`).

## Sources

- Unicode blog, ICU 78.2 and CLDR 48.1: https://blog.unicode.org/2026/01/unicode-icu-782-and-cldr-481-released.html
- Unicode blog, ICU 78.3 and CLDR 48.2: http://blog.unicode.org/2026/03/unicode-icu-783-and-cldr-482-released.html
- ICU symbol renaming (`uvernum.h`, `urename.h`): https://github.com/unicode-org/icu/blob/main/icu4c/source/common/unicode/urename.h
- Microsoft, ICU on Windows: https://learn.microsoft.com/en-us/windows/win32/intl/international-components-for-unicode--icu-
- MSVC STL `tzdb.cpp`: https://raw.githubusercontent.com/microsoft/STL/main/stl/src/tzdb.cpp
- Wine bug 53354: https://bugs.winehq.org/show_bug.cgi?id=53354
- Android internationalization guide: https://developer.android.com/guide/topics/resources/internationalization
- NDK ICU4C reference: https://developer.android.com/ndk/reference/group/i-c-u4-c
- android.icu `DateFormat`: https://developer.android.com/reference/android/icu/text/DateFormat
- android.icu `NumberFormat`: https://developer.android.com/reference/android/icu/text/NumberFormat
- android.icu `ListFormatter`: https://developer.android.com/reference/android/icu/text/ListFormatter
- CoreFoundation `CFDateFormatter.h` (mirror): https://github.com/opensource-apple/CF/blob/master/CFDateFormatter.h
- CoreFoundation `CFNumberFormatter.h` (mirror): https://github.com/opensource-apple/CF/blob/master/CFNumberFormatter.h
- Apple, CFDateFormatter (title only returned; availability not verified): https://developer.apple.com/documentation/corefoundation/cfdateformatter
- Foundation `NSListFormatter.h`, iPhoneOS 13.0 SDK (third-party mirror): https://github.com/xybp888/iOS-SDKs/blob/master/iPhoneOS13.0.sdk/System/Library/Frameworks/Foundation.framework/Headers/NSListFormatter.h
- ADR 0005 (repo): `docs/decisions/0005-time-zones-per-platform.md`
