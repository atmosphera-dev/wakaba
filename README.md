<!--
SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Wakaba

A browser for kids to learn how the web and browsers work. It never records
what the kid does, and it only remembers things when a profile was unlocked
with its password.

It is at its very beginning: one window that shows one page and stores nothing.
Linux only for now.

## Build and test

Needs CMake 3.25+, Ninja, a C++20 compiler, Qt 6.8+ (Core, Quick, Network and
Test), GLib and the Alloy SDK, which `tools/fetch_deps.py` downloads:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DALLOY_SDK_DIR=<value>
cmake --build build
ctest --test-dir build --output-on-failure
build/bin/wakaba wikipedia.org
```

The `browserwindow` tests open windows and need a desktop session; `program`
needs the niri desktop and is skipped elsewhere.

`profiles` checks password profiles with the real engine, without a screen. It takes
about ten minutes; its test of a full disk needs `sudo` without a password and is
skipped otherwise.

Without `ALLOY_SDK_DIR`, or with `-DWAKABA_BUILD_BROWSER=OFF`, only the core
logic and its tests are built. They need nothing but Qt's Core, Gui and Test.

## Dependencies

`pins.json` lists the prebuilt dependencies and their checksums. Fetching them
needs Python 3.12+ and the `zstd` command:

```sh
tools/fetch_deps.py
```

It prints the `ALLOY_SDK_DIR` value to use.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE).
