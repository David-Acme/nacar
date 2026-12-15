# Security policy

nacar is pre-1.0. Only the `main` branch is supported. Fixes go to `main` and are not backported.

## Report a vulnerability

Do not report a security problem in a public issue, pull request or discussion.

Report it privately through GitHub's private vulnerability reporting:
https://github.com/David-Acme/nacar/security/advisories/new

Include:

- The commit you tested, and the preset or platform: compiler, operating system and C++ library version.
- What the problem is and what an attacker could do with it.
- The input or steps that show it: a file, a TZ string, a byte sequence or a short program.
- What you expected and what happened: a crash, a wrong result, a memory error or a hang.
- A fix, if you have one. This is optional.

The maintainer aims to acknowledge a report within 7 days. After that, the maintainer and you agree on a timetable for the fix and for disclosure.

## Areas of interest

nacar parses data that can come from outside the program. These parts matter most:

- TZif files, read by `src/base/time/tzif.cc`.
- POSIX TZ rules, read by `src/base/time/posix-tz.cc`, both in TZif footers and in TZ settings.
- Android packed tzdata, read by `src/base/time/packed-tzdata.cc`.
- Text handling in `src/base/text/`: UTF-8 decoding, normalization and number parsing.

Test only your own copies of nacar.
