#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Quits the real program with real keys and looks whether anything goes on running.

Usage: test_quit.py <wakaba>. Needs a Wayland desktop that takes keys from the
wtype command, such as niri or sway; elsewhere it is skipped.
"""

import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

import test_program
from test_program import Pages, Run, files, processes, wait_for


def press(*keys):
    """Press one key, held together with the modifiers before it."""
    *modifiers, key = keys
    held = [part for name in modifiers for part in ('-M', name)]
    subprocess.run(['wtype', *held, '-k', key], check=True)
    # Nothing outside tells when the program has taken it, and a computer can be busy.
    time.sleep(1.5)


class TestQuit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # Each wtype is a keyboard that is plugged in and out again. Where there is no real
        # one, a busy program would miss what is typed on it, so one stays plugged in.
        keyboard = subprocess.Popen(['wtype', '-s', '3600000'])
        cls.addClassCleanup(keyboard.wait)
        cls.addClassCleanup(keyboard.kill)

    def setUp(self):
        self.directory = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.directory)
        self.pages = Pages()
        self.addCleanup(self.pages.server_close)
        self.addCleanup(self.pages.shutdown)

    def start(self, path=''):
        self.pages.loaded.clear()
        run = Run(self.directory, f'127.0.0.1:{self.pages.server_port}/{path}')
        self.addCleanup(run.process.kill)
        self.assertTrue(self.pages.loaded.wait(30), 'the page did not load')
        # The keyboard follows the new window a little later.
        time.sleep(3)
        self.assertGreater(len(processes()), 3)
        return run

    def check_end(self, run):
        self.assertEqual(run.process.wait(timeout=30), 0)
        wait_for(lambda: not processes(), 'the processes to end', 10)
        self.assertEqual(files(run.temporary), [])

    def start_empty(self):
        run = Run(self.directory)
        self.addCleanup(run.process.kill)
        # As for a loaded page, let the keyboard follow the new window.
        time.sleep(3)
        self.assertIsNone(run.process.poll())
        return run

    def test_empty_keys(self):
        run = self.start_empty()
        press('ctrl', 'q')
        self.check_end(run)

    def test_empty_menu(self):
        run = self.start_empty()
        press('F10')
        # Tabs add "New tab" before the no-profile window entry.
        for _ in range(4):
            press('Down')
        press('Return')
        self.check_end(run)

    def test_keys(self):
        run = self.start()
        press('ctrl', 'q')
        self.check_end(run)

    def test_stuck_page(self):
        run = self.start('stuck')
        press('ctrl', 'q')
        self.check_end(run)

    def test_menu_with_two_windows(self):
        run = self.start()
        before = len(processes())
        # "New tab" comes first; the next entry opens another window.
        press('F10')
        press('Down')
        press('Return')
        time.sleep(5)
        self.assertIsNone(run.process.poll())
        self.assertGreaterEqual(len(processes()), before)
        press('F10')
        for _ in range(4):
            press('Down')
        press('Return')
        self.check_end(run)


if __name__ == '__main__':
    if not os.environ.get('WAYLAND_DISPLAY') or not shutil.which('wtype'):
        print('This test needs a Wayland desktop and wtype.')
        sys.exit(test_program.SKIPPED)
    test_program.program = os.path.abspath(sys.argv.pop(1))
    unittest.main()
