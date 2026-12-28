<!--
SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Wakaba

A browser for kids to learn how the web and browsers work. It never records
what the kid does, and it only remembers things when a profile was unlocked
with its password.

It is at its very beginning: one window that shows one page beside its source
and stores nothing. Where a site can't be shown, a page of Wakaba's own says
why. Pointing at something marks it on both sides, and its numbers can be
dragged to see what changes. Profiles can be made, locked and unlocked in a
preview. Their encryption is there too, but not connected to it yet. Linux only
for now.

## Build and test

Needs CMake 3.25+, Ninja, a C++20 compiler, Qt 6.8+ (Base and Declarative,
and Svg for the tests), GLib, libxcb and the Alloy SDK, which `tools/fetch_deps.py` downloads:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DALLOY_SDK_DIR=<value>
cmake --build build
ctest --test-dir build --output-on-failure
build/bin/wakaba wikipedia.org
```

The `browserwindow`, `dialogs`, `downloads`, `openbook` and `windowdownloads`
tests open windows and need a desktop session, and `openbook` the `openssl`
command; `program` needs the niri desktop and is skipped elsewhere.
`clipboardbridge` is skipped without a Wayland desktop with an X server,
`wl-clipboard` and `xclip`. `clipboardwait` and `sharedclipboard` start X servers
of their own with `Xvfb`, one of them with `openbox`, and are skipped without
these; the second one also needs `xclip`. `downloads` tries out a full disk only when
`WAKABA_SMALL_DISK` names a directory on a disk of about 1 MB.

`profiles` checks password profiles with the real engine, without a screen. It takes
about ten minutes; its tests of a full disk need `sudo` without a password and
`e2fsprogs` for the ext4 fixture, and are skipped without permission to mount it.

`python3 -B tests/browser/test_cookie_shutdown.py <profileprobe> <workspace>` is an opt-in
400-case fresh-cookie investigation, not part of the default test run. It
requires an isolated test guest workspace and `ionice`. Half the cases use
nice-19 CPU/disk workers for at most three seconds. It never requests a cookie
flush or reads a saved-cookie baseline before the write. Each case restarts
and reads the cookie, localStorage and IndexedDB; failures return a nonzero
exit and remain in `<workspace>/logs/results.jsonl`.
`--flush` is a separate diagnostic control requiring the probe's
`flush cookies` command; it is never part of the baseline or product shutdown.
Guest-root `python3 -B tests/browser/trace_cookie_shutdown.py <guest-workspace>` records
native save, commit, deadline and lock events in its own trace instance.
After stopping it with `<guest-workspace>/run/trace.stop`,
`python3 -B tests/browser/analyze_cookie_shutdown.py <workspace> <trace-file>` joins those
events with the page acknowledgements and restart results.

Without `ALLOY_SDK_DIR`, or with `-DWAKABA_BUILD_BROWSER=OFF`, only the core
logic and the look are built, with their tests. With `-DWAKABA_BUILD_UI=OFF` as
well, only the core logic is, which needs nothing but Qt's Core and Test.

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

`packages/debian-13.txt` lists what the built program needs to run on Debian 13:

```sh
sudo apt-get install $(grep -v '^#' packages/debian-13.txt)
```

`pins.json` lists the prebuilt dependencies and their checksums. Fetching them
needs Python 3.12+ and the `zstd` command:

```sh
tools/fetch_deps.py
```

It prints the `ALLOY_SDK_DIR` value to use.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). The fonts in `src/ui/fonts` are under
the SIL Open Font License; their notices are beside them. `tools/make_fonts.py`
made them from DM Sans, Source Serif 4 and JetBrains Mono.
