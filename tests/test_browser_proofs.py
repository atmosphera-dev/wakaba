# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

import os
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent / "browser"))

from proofchecks import (require_complete_scan, require_stored_outcome, retry_click,
                         windows_owned_by)
from test_program import listening_sockets


class BrowserProofs(unittest.TestCase):
    def test_incomplete_memory_scan_cannot_pass(self):
        require_complete_scan([])
        with self.assertRaises(unittest.SkipTest):
            require_complete_scan(["renderer: Permission denied"])

    def test_bad_profile_values_cannot_pass(self):
        require_stored_outcome("Locked", None, "expected")
        require_stored_outcome("Unlocked", "expected", "expected")
        require_stored_outcome("Unlocked", None, "expected", True)
        for state, observed, locked in (
                ("Unlocked", "unexpected", False), ("Unlocked", "unexpected", True),
                ("Unlocked", None, False), ("Unlocking", None, False)):
            with self.subTest(state=state, observed=observed, locked=locked):
                with self.assertRaises(AssertionError):
                    require_stored_outcome(state, observed, "expected", locked)

    def test_click_retry_ends_without_an_acknowledgement(self):
        clock = [0]
        clicks = []
        def wait(seconds):
            clock[0] += seconds
        with self.assertRaises(AssertionError):
            retry_click(lambda: clicks.append(True), lambda: False, 5,
                        clock=lambda: clock[0], wait=wait)
        self.assertEqual(len(clicks), 2)
        retry_click(lambda: self.fail("already acknowledged"), lambda: True, 5)

    def test_process_count_is_not_window_count(self):
        windows = [{"id": 1, "pid": 10}, {"id": 2, "pid": 20}, {"id": 3, "pid": 10}]
        self.assertEqual([w["id"] for w in windows_owned_by(windows, 10)], [1, 3])
        self.assertEqual(windows_owned_by(windows[:1], 10), [windows[0]])

    def test_only_owned_listeners_count(self):
        with tempfile.TemporaryDirectory() as directory:
            proc = Path(directory)
            fd = proc / "10/fd"
            fd.mkdir(parents=True)
            (fd / "3").symlink_to("socket:[42]")
            (proc / "net").mkdir()
            (proc / "net/tcp").write_text(
                "header\n0: local-one remote 0A 0 0 0 0 0 42\n"
                "1: unrelated remote 0A 0 0 0 0 0 99\n"
                "2: connected remote 01 0 0 0 0 0 42\n")
            (proc / "net/tcp6").write_text("header\n")
            self.assertEqual(listening_sockets([10], proc), {"local-one"})
            self.assertEqual(listening_sockets([], proc), set())


if __name__ == "__main__":
    unittest.main()
