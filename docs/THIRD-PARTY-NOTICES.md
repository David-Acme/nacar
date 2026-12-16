# Third-party notices

nacar itself is under the MIT licence in `LICENSE`. This repository also
contains third-party material. Each entry below names the files, the source,
the licence and the notice that the licence requires to travel with copies.

Libraries that come through Conan (`conanfile.py`) are not stored in this
repository. Their licences ship in each Conan package.

## CLDR plural rules

- Files: `src/base/locale/plurals/plurals.xml` and
  `src/base/locale/plurals/ordinals.xml`, from CLDR release 49 (pinned in
  `src/base/locale/plurals/pin.cmake`).
- Shipped: yes. `nacar-plurals` compiles them into the table that
  `nacar::base-locale` embeds, so apps that link nacar redistribute the data.
- Licence: Unicode License V3. The files carry their own copyright lines
  ("Copyright © 1991-2025 Unicode, Inc." and "Copyright © 1991-2026 Unicode,
  Inc.").

## Unicode GraphemeBreakTest

- Files: `tests/data/unicode/GraphemeBreakTest-18.0.0.txt`, unchanged.
  `tests/data/unicode/README.txt` gives its URL and checksum.
- Shipped: no. Test data only.
- Licence: Unicode License V3.

## JSONTestSuite

- Files: `tests/data/json-test-suite/*.json`, an unmodified subset of
  https://github.com/nst/JSONTestSuite at commit 1ef36fa0.
- Shipped: no. Test data only.
- Licence: MIT.

```text
MIT License

Copyright (c) 2016 Nicolas Seriot

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Yoga test fixtures

- Files: `tests/unit/layout-yoga-fixtures-test.cc`. The cases are ported from
  the generated tests of Yoga 3.2.0 (`tests/generated/` in
  https://github.com/facebook/yoga), whose headers read "Copyright (c) Meta
  Platforms, Inc. and affiliates" and "licensed under the MIT license".
- Shipped: no. Test code only. The Yoga library itself comes through Conan.
- Licence: MIT. The licence file of Yoga 3.2.0 reads:

```text
MIT License

Copyright (c) Facebook, Inc. and its affiliates.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## DejaVu Sans subset (test font)

- Files: `tests/data/fonts/nacar-test-sans.ttf`, a 428-glyph subset of DejaVu
  Sans. Its name records read NacarTestSans, because the Bitstream Vera
  licence does not allow a modified font to carry the Bitstream or Vera names.
  The full licence text is beside it in `tests/data/fonts/DejaVu-LICENSE.txt`.
- Shipped: no. Test data only, embedded in the `nacar-test-text` test
  executable.
- Licence: the Bitstream Vera Fonts licence and the Arev Fonts licence; the
  DejaVu changes are in the public domain. The notices that must travel with
  copies are "Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved.
  Bitstream Vera is a trademark of Bitstream, Inc." and "Copyright (c) 2006 by
  Tavmjong Bah. All Rights Reserved.", together with the permission notices in
  `DejaVu-LICENSE.txt`.

## Unicode License V3

The CLDR and Unicode entries above are under this licence, as published at
https://www.unicode.org/license.txt:

```text
UNICODE LICENSE V3

COPYRIGHT AND PERMISSION NOTICE

Copyright © 1991-2026 Unicode, Inc.

NOTICE TO USER: Carefully read the following legal agreement. BY
DOWNLOADING, INSTALLING, COPYING OR OTHERWISE USING DATA FILES, AND/OR
SOFTWARE, YOU UNEQUIVOCALLY ACCEPT, AND AGREE TO BE BOUND BY, ALL OF THE
TERMS AND CONDITIONS OF THIS AGREEMENT. IF YOU DO NOT AGREE, DO NOT
DOWNLOAD, INSTALL, COPY, DISTRIBUTE OR USE THE DATA FILES OR SOFTWARE.

Permission is hereby granted, free of charge, to any person obtaining a
copy of data files and any associated documentation (the "Data Files") or
software and any associated documentation (the "Software") to deal in the
Data Files or Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, and/or sell
copies of the Data Files or Software, and to permit persons to whom the
Data Files or Software are furnished to do so, provided that either (a)
this copyright and permission notice appear with all copies of the Data
Files or Software, or (b) this copyright and permission notice appear in
associated Documentation.

THE DATA FILES AND SOFTWARE ARE PROVIDED "AS IS", WITHOUT WARRANTY OF ANY
KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
THIRD PARTY RIGHTS.

IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS INCLUDED IN THIS NOTICE
BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT OR CONSEQUENTIAL DAMAGES,
OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS,
WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION,
ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THE DATA
FILES OR SOFTWARE.

Except as contained in this notice, the name of a copyright holder shall
not be used in advertising or otherwise to promote the sale, use or other
dealings in these Data Files or Software without prior written
authorization of the copyright holder.
```

## SDL3

- Files: none in this repository. SDL 3.4.16 comes through Conan (`sdl/3.4.16`)
  from https://www.libsdl.org, and is linked statically into `nacar::platform`
  on Linux, Windows and macOS.
- Shipped: yes, in any program that links `nacar::platform`.
- Licence: zlib. The licence file of SDL 3.4.16 reads:

```text
Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>

This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
   claim that you wrote the original software. If you use this software
   in a product, an acknowledgment in the product documentation would be
   appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
```
