<!--
SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Wakaba

A browser for kids to learn how the web and browsers work. It never records
what the kid does, and it only remembers things when a profile was unlocked
with its password.

This repository currently holds the core logic, and the window with made-up pages.
Profiles can be made, locked and unlocked in it, but nothing is encrypted yet. It
can't open real pages yet.

## Build and test

Needs CMake 3.25+, Ninja, a C++20 compiler and Qt 6.8+ (Base, Declarative and
Svg).

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

To see the window with a made-up page (frames 1 to 6 and 11 to 18), one of Wakaba's
own screens, or to write Wakaba's own pages, such as "No such place", to files for
any browser:

```sh
build/tests/ui/wakaba_preview --frame 1
build/tests/ui/wakaba_preview --screen records
build/tests/ui/wakaba_preview --screen new-profiles
build/tests/ui/wakaba_preview --write-pages .
```

## Dependencies

`pins.json` lists the prebuilt dependencies and their checksums. Fetching them
needs Python 3.12+ and the `zstd` command:

```sh
tools/fetch_deps.py
```

It prints the `ALLOY_SDK_DIR` value to use. The core and its tests don't need
the SDK.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). The fonts in `src/ui/fonts` are under
the SIL Open Font License; their notices are beside them. `tools/make_fonts.py`
made them from DM Sans, Source Serif 4 and JetBrains Mono.
