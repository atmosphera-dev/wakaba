# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""Actual profile-window password path, searched externally after submission.

This entry point consumes its own probe argument and passes it explicitly to
the test_profiles process wrapper and scanner. No profile/cookie/forget case is run.
"""

import pathlib
import secrets
import sys
import tempfile
import time
import unicodedata
import unittest

import test_profiles as support
from proofchecks import proof_exit_code, require_complete_scan


class ProfileFlowMemory(unittest.TestCase):
    def test_submitted_password_is_not_retained(self):
        password = "profile-caf\u00e9-" + secrets.token_hex(16)
        wrong = "wrong-" + secrets.token_hex(16)
        with tempfile.TemporaryDirectory(prefix="profileflow-") as directory:
            root = pathlib.Path(directory)
            app = support.Wakaba(root, PROBE).ready()
            try:
                app.create("school", password)
                self.assert_absent(app, password, "created")
                app.send("lock")
                app.wait("locked")
                app.send("unlock", password=support.scrambled(wrong))
                app.wait("refused")
                self.assert_absent(app, wrong, "refused")
                equivalent = unicodedata.normalize("NFD", password)
                app.send("unlock", password=support.scrambled(equivalent))
                app.wait("unlocked")
                self.assert_absent(app, password, "unlocked, NFC")
                self.assert_absent(app, equivalent, "unlocked, NFD")
                for path in (root / "wakaba").rglob("*"):
                    if path.is_file():
                        content = path.read_bytes()
                        for pattern in support.forms(password).values():
                            self.assertFalse(pattern in content, str(path.relative_to(root)))
                # Positive control: the same reader finds an intentionally retained
                # whole password in the same process, without a blind skip.
                app.send("keep password", password=support.scrambled(password))
                app.wait("kept")
                found, unread = app.search(password)
                require_complete_scan(unread)
                self.assertTrue(found, "positive-control password was not found")
                app.send("stop")
                app.wait("stopped")
                self.assertEqual(app.process.wait(support.PATIENCE), 0)
            finally:
                if app.process.poll() is None:
                    app.process.kill()
                    app.process.wait()
                app.process.stdout.close()
                app.close()

    def test_closing_in_two_windows(self):
        password = "profile-" + secrets.token_hex(16)
        with tempfile.TemporaryDirectory(prefix="profileflow-") as directory:
            app = support.Wakaba(pathlib.Path(directory), PROBE).ready()
            try:
                app.create("school", password)
                app.send("another window")
                self.assertEqual(app.wait("windows")["open"], 2)
                app.send("close profile")
                self.wait_for_windows(app, 1)
                self.assert_absent_once_readable(app, password, "closed in one of two windows")
                app.send("choose")
                self.assertEqual(app.wait("windows")["open"], 2)
                app.send("close window")
                app.wait("window closed")
                self.wait_for_windows(app, 1)
                self.assert_absent_once_readable(app, password, "one of two windows closed")
                app.send("lock")
                app.wait("locked")
                self.assert_absent_once_readable(app, password, "all locked")
                app.send("unlock", password=support.scrambled(password))
                app.wait("unlocked")
                self.wait_for_windows(app, 1)
                app.send("close profile")
                app.wait("locked")
                self.assert_absent_once_readable(app, password, "closed in the last window")
                app.send("keep password", password=support.scrambled(password))
                app.wait("kept")
                found, unread = app.search(password)
                require_complete_scan(unread)
                self.assertTrue(found, "positive-control password was not found")
                app.send("stop")
                app.wait("stopped")
                self.assertEqual(app.process.wait(support.PATIENCE), 0)
            finally:
                if app.process.poll() is None:
                    app.process.kill()
                    app.process.wait()
                app.process.stdout.close()
                app.close()

    def wait_for_windows(self, app, count):
        end = time.monotonic() + support.PATIENCE
        while True:
            app.send("windows")
            if app.wait("windows")["open"] == count:
                return
            self.assertLess(time.monotonic(), end, "the profile is still open elsewhere")
            time.sleep(0.05)

    def assert_absent_once_readable(self, app, text, stage):
        # Memory that is just given back, like that of a window that has gone, can't be read by
        # anybody for a moment. What could be read counts each time.
        for _ in range(10):
            found, unread = app.search(text)
            self.assertFalse(found, f"{stage}: {len(found)} retained copies")
            if not unread:
                break
            time.sleep(1)
        self.assert_absent(app, text, stage)

    def assert_absent(self, app, text, stage):
        found, unread = app.search(text)
        self.assertFalse(found, f"{stage}: {len(found)} retained copies")
        require_complete_scan(unread)
        print(f"{stage}: no submitted password found in process tree", flush=True)


if __name__ == "__main__":
    PROBE = sys.argv.pop(1)
    program = unittest.main(exit=False)
    sys.exit(proof_exit_code(program.result))
