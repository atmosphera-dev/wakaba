#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Quits the real program with real keys and looks whether anything goes on running.

Usage: test_quit.py <wakaba>. Opt-in only: WAKABA_TEST_UINPUT=1, a niri
Wayland session, Python evdev and writable /dev/uinput; otherwise skipped.
"""

import os
import shutil
import sys
import tempfile
import time
import unittest

import test_program
from test_program import Pages, Run, files, processes, wait_for
from uinputkeys import KernelKeyboard, has_wakaba_focus, input_skip_reason


class TestQuit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if reason := input_skip_reason():
            raise unittest.SkipTest(reason)
        try:
            cls.keyboard = KernelKeyboard.open()
        except OSError as error:
            raise unittest.SkipTest(f'Cannot create the test keyboard through /dev/uinput: {error}')
        cls.addClassCleanup(cls.keyboard.close)

    def setUp(self):
        if self.keyboard.stopped:
            self.skipTest('Keyboard input stopped after losing Wakaba focus.')
        self.directory = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.directory)
        self.pages = Pages()
        self.addCleanup(self.pages.server_close)
        self.addCleanup(self.pages.shutdown)

    def start(self, path=''):
        self.pages.expect(f'/{path}')
        run = Run(self.directory, f'127.0.0.1:{self.pages.server_port}/{path}')
        self.run_pid = run.process.pid
        self.addCleanup(self.stop_run, run)
        self.assertTrue(self.pages.loaded.wait(30), 'the page did not load')
        self.wait_for_the_keyboard()
        self.assertGreater(len(processes()), 3)
        return run

    @staticmethod
    def stop_run(run):
        if run.process.poll() is None:
            run.process.kill()
        run.process.wait(timeout=30)

    def wait_for_the_keyboard(self):
        """It follows the new window, which takes its time on a busy computer."""
        wait_for(lambda: has_wakaba_focus(self.run_pid), 'the keyboard to follow the window')
        # The program hears of that a little later than anybody can see it from outside.
        time.sleep(1)

    def press(self, *keys):
        self.keyboard.press(self.run_pid, *keys)
        # Nothing outside tells when the program has taken it, and a computer can be busy.
        time.sleep(1.5)

    def check_end(self, run):
        self.assertEqual(run.process.wait(timeout=30), 0)
        wait_for(lambda: not processes(), 'the processes to end', 10)
        self.assertEqual(files(run.temporary), [])

    def start_empty(self):
        run = Run(self.directory)
        self.run_pid = run.process.pid
        self.addCleanup(self.stop_run, run)
        self.wait_for_the_keyboard()
        self.assertIsNone(run.process.poll())
        return run

    def test_empty_keys(self):
        run = self.start_empty()
        self.press('ctrl', 'q')
        self.check_end(run)

    def test_empty_menu(self):
        run = self.start_empty()
        self.press('F10')
        # On the welcome page: New window, About, Quit.
        for _ in range(2):
            self.press('Down')
        self.press('Return')
        self.check_end(run)

    def test_keys(self):
        run = self.start()
        self.press('ctrl', 'q')
        self.check_end(run)

    def test_stuck_page(self):
        run = self.start('stuck')
        self.press('ctrl', 'q')
        self.check_end(run)

    def test_menu_with_two_windows(self):
        run = self.start()
        # "New tab" comes first; the next entry opens a window.
        self.press('F10')
        self.press('Down')
        self.press('Return')
        wait_for(lambda: len(run.windows()) == 2, 'two windows owned by Wakaba')
        self.assertIsNone(run.process.poll())
        self.press('F10')
        # Source, Settings, About, Quit.
        for _ in range(5):
            self.press('Down')
        self.press('Return')
        self.check_end(run)


if __name__ == '__main__':
    if reason := input_skip_reason():
        print(reason)
        sys.exit(test_program.SKIPPED)
    test_program.program = os.path.abspath(sys.argv.pop(1))
    unittest.main()
