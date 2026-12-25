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

Needs CMake 3.25+, Ninja, a C++20 compiler and Qt 6 (Core and Test).

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## License

GPL-3.0-or-later, see [LICENSE](LICENSE).
