<!--
SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Touchpad scrolling from InterActive

`ScrollBehavior`, `ScrollPhysics` and `WaylandHoldAdapter` are files of InterActive,
unchanged, from `src/controls` at commit `0c33725c9436c3b0443d49d98c209adbc2c0afa0`
(branch `feat/trackpad-scrolling`, not released yet). InterActive is under
LGPL-3.0-or-later, Copyright (C) 2026 InterActive contributors; the license is in
`LICENSES/LGPL-3.0-or-later.txt`.

Don't change these files here. When InterActive is released with them, this folder is
replaced by the library.

`standin/Appearance.h` is ours. It replaces the part of the library that these files
get their settings from.
