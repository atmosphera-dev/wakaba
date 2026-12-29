# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent / "browser"))

from proofchecks import (proof_exit_code, require_complete_scan, require_stored_outcome, retry_click,
                         scan_memory, windows_owned_by)
from test_program import listening_sockets
from test_profiles import Wakaba


class BrowserProofs(unittest.TestCase):
    def test_native_shutdown_crash_cannot_be_reported_as_success(self):
        probe = Wakaba.__new__(Wakaba)
        probe.wait = mock.Mock(side_effect=AssertionError("ended before stopped"))
        probe.close = mock.Mock()
        probe.process = mock.Mock(returncode=-6)
        probe.errors = io.StringIO("Detected dangling raw_ptr in unretained")
        with self.assertRaisesRegex(AssertionError, "ended before stopped"):
            probe.stopped()
        probe.close.assert_not_called()

    def test_stopped_receipt_does_not_hide_a_bad_exit(self):
        probe = Wakaba.__new__(Wakaba)
        probe.wait = mock.Mock()
        probe.close = mock.Mock()
        probe.process = mock.Mock()
        probe.process.wait.return_value = -11
        probe.pid, probe.seen = 100, []
        self.assertEqual(probe.stopped(), -11)
        probe.close.assert_called_once()

    def test_incomplete_proof_is_skipped_but_never_hides_failure(self):
        for successful, skipped, expected in (
                (True, [], 0), (True, [("scan", "unread")], 77),
                (False, [], 1), (False, [("scan", "unread")], 1)):
            with self.subTest(successful=successful, skipped=skipped):
                result = mock.Mock(skipped=skipped)
                result.wasSuccessful.return_value = successful
                self.assertEqual(proof_exit_code(result), expected)

    def test_incomplete_memory_scan_cannot_pass(self):
        require_complete_scan([])
        with self.assertRaises(unittest.SkipTest):
            require_complete_scan(["renderer: Permission denied"])

    def test_mapping_errors_are_incomplete_and_do_not_hide_later_matches(self):
        maps = ["0-4 r--p 0 00:00 0 /unread", "4-8 r--p 0 00:00 0 /readable"]
        for operation, error in (("seek", OSError("cannot seek")),
                                 ("read", OSError("cannot read")),
                                 ("seek", ValueError("bad offset")),
                                 ("seek", OverflowError("large offset"))):
            with self.subTest(operation=operation, error=error):
                memory = mock.Mock()
                memory.read.side_effect = [error, b"lava"] if operation == "read" else [b"lava"]
                if operation == "seek":
                    memory.seek.side_effect = [error, None]
                places, unread = scan_memory(memory, maps, {"utf-8": b"lava"}, "renderer")
                self.assertEqual(len(places), 1)
                self.assertEqual(places[0]["at"], "0x4")
                self.assertEqual(places[0]["process"], "renderer")
                self.assertEqual(len(unread), 1)
                self.assertIn("/unread", unread[0])
                self.assertIn("0-4", unread[0])
                with self.assertRaises(unittest.SkipTest):
                    require_complete_scan(unread)

    def test_short_mapping_reads_keep_matches_but_are_incomplete(self):
        for content in (b"", b"lava"):
            with self.subTest(content=content):
                places, unread = scan_memory(io.BytesIO(content),
                        ["0-8 r--p 0 00:00 0 /short"], {"utf-8": b"lava"}, "browser")
                self.assertEqual(len(places), bool(content))
                self.assertEqual(len(unread), 1)
                self.assertIn(f"{len(content)} of 8", unread[0])
                with self.assertRaises(unittest.SkipTest):
                    require_complete_scan(unread)

    def test_only_named_kernel_mappings_are_excluded(self):
        memory = mock.Mock()
        memory.read.return_value = b"lavalava"
        maps = [f"0-8 r--p 0 00:00 0 {name}" for name in
                ("[vvar]", "[vvar_vclock]", "[vsyscall]", "[vdso]", "[vvar-copy]", "/ordinary")]
        maps += ["0-8 ---p 0 00:00 0 /not-readable"]
        places, unread = scan_memory(memory, maps, {"utf-8": b"lava"}, "browser")
        self.assertEqual(unread, [])
        require_complete_scan(unread)
        self.assertEqual(memory.read.call_count, 3)
        self.assertEqual([place["in"] for place in places],
                         ["[vdso]", "[vdso]", "[vvar-copy]", "[vvar-copy]",
                          "/ordinary", "/ordinary"])
        self.assertEqual([place["at"] for place in places], ["0x0", "0x4"] * 3)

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
