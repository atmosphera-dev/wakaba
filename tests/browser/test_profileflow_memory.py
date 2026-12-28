# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""Actual profile-window password path, searched externally after submission.

The existing test_profiles module consumes the probe argument and supplies
the same process-tree memory scanner. No profile/cookie/forget case is run.
"""

import pathlib
import secrets
import tempfile
import unicodedata
import unittest

import test_profiles as support


class ProfileFlowMemory(unittest.TestCase):
    def test_submitted_password_is_not_retained(self):
        password = "profile-caf\u00e9-" + secrets.token_hex(16)
        wrong = "wrong-" + secrets.token_hex(16)
        with tempfile.TemporaryDirectory(prefix="profileflow-") as directory:
            root = pathlib.Path(directory)
            app = support.Wakaba(root).ready()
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
                self.assertFalse(unread, unread)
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

    def assert_absent(self, app, text, stage):
        found, unread = app.search(text)
        self.assertFalse(unread, f"{stage}: unread process memory: {unread}")
        self.assertFalse(found, f"{stage}: {len(found)} retained copies")
        print(f"{stage}: no submitted password found in process tree", flush=True)


if __name__ == "__main__":
    unittest.main()
