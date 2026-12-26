#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs a test on an X server of its own, whatever desktop there is.

Usage: on_xserver.py [--window-manager <program>] <test> [arguments]. Skipped
when Xvfb or the window manager isn't installed.
"""

import argparse
import os
import shutil
import subprocess
import sys

SKIPPED = 77


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--window-manager')
    parser.add_argument('command', nargs=argparse.REMAINDER)
    options = parser.parse_args()
    for program in filter(None, ['Xvfb', options.window_manager]):
        if not shutil.which(program):
            print(f'Skipped: needs {program}')
            return SKIPPED

    # The server picks a free number and tells it once it can be used.
    read_end, write_end = os.pipe()
    server = subprocess.Popen(
        ['Xvfb', '-displayfd', str(write_end), '-screen', '0', '1600x1000x24', '-nolisten', 'tcp'],
        pass_fds=[write_end], stderr=subprocess.DEVNULL)
    os.close(write_end)
    manager = None
    try:
        with os.fdopen(read_end) as pipe:
            number = pipe.readline().strip()
        if not number:
            print('Xvfb did not start')
            return 1
        environment = dict(os.environ, DISPLAY=f':{number}', QT_QPA_PLATFORM='xcb',
                           XDG_SESSION_TYPE='x11')
        environment.pop('WAYLAND_DISPLAY', None)
        if options.window_manager:
            manager = subprocess.Popen([options.window_manager], env=environment,
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return subprocess.run(options.command, env=environment).returncode
    finally:
        for process in filter(None, [manager, server]):
            process.terminate()
            process.wait()


if __name__ == '__main__':
    sys.exit(main())
