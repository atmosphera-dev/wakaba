<!--
SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Wakaba

A browser for kids to learn how the web and browsers work. It never records
what the kid does, and it only remembers things when a profile was unlocked
with its password.

This repository currently holds the core logic only; there is no window yet.

## Build and test

Needs CMake 3.25+, Ninja, a C++20 compiler and Qt 6 (Core, Gui and Test).

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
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

GPL-3.0-or-later, see [LICENSE](LICENSE).
