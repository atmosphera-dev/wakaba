# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""Actual profile-window password path, searched externally after submission, and what stays of
a page when its place has ended.

This entry point consumes its own probe argument and passes it explicitly to
the test_profiles process wrapper and scanner. No profile/cookie/forget case is run.
"""

import collections
import http.server
import os
import pathlib
import secrets
import signal
import sys
import tempfile
import threading
import time
import unicodedata
import unittest

import memoryowners
import test_profiles as support
import test_systemlocks as systemlocks
from proofchecks import SCANS, proof_exit_code, require_complete_scan, scan_until_complete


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
                found, unread = scan_until_complete(lambda: app.search(password))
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

    def test_changed_password_is_not_retained(self):
        password = "before-caf\u00e9-" + secrets.token_hex(16)
        following = "after-caf\u00e9-" + secrets.token_hex(16)
        last = "last-" + secrets.token_hex(16)
        wrong = "wrong-" + secrets.token_hex(16)
        with tempfile.TemporaryDirectory(prefix="profileflow-") as directory:
            root = pathlib.Path(directory)
            app = support.Wakaba(root, PROBE).ready()
            try:
                app.create("school", password)
                self.change(app, wrong, following)
                self.assertTrue(app.wait("change ended")["wrong"])
                self.assert_all_absent(app, (wrong, password, following), "wrong password")

                self.change(app, password, following)
                ended = app.wait("change ended")
                self.assertTrue(ended["done"] and not ended["wrong"], ended)
                self.assert_all_absent(app, (password, following), "changed")

                # It ends before the writing or after it. Both are right, and it is known which.
                app.seen.clear()
                self.change(app, following, last, lock=True)
                while not {"change ended", "locked"} <= {event["event"] for event in app.seen}:
                    app.wait_any()
                ended = next(e for e in app.seen if e["event"] == "change ended")
                self.assertTrue(ended["locked"], ended)
                print(f"locked in the middle, changed: {ended['done']}", flush=True)
                self.assert_all_absent(app, (following, last), "locked in the middle")
                right, other = (last, following) if ended["done"] else (following, last)
                for refused in (password, other):
                    app.send("unlock", password=support.scrambled(refused))
                    app.wait("refused")
                app.send("unlock", password=support.scrambled(right))
                app.wait("unlocked")
                for path, content in support.content_of(root).items():
                    for text in (password, following, last, wrong):
                        for pattern in support.forms(text).values():
                            self.assertNotIn(pattern, content, str(path))

                # Positive control: the same search finds one that somebody keeps.
                app.send("keep password", password=support.scrambled(last))
                app.wait("kept")
                found, unread = scan_until_complete(lambda: app.search(last))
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

    def change(self, app, current, following, lock=False):
        app.send("change password", password=support.scrambled(current),
                 next=support.scrambled(following), lock=lock)

    def assert_all_absent(self, app, texts, stage):
        for text in texts:
            self.assert_absent(app, text, f"{stage}, {text.split('-')[0]}")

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
                self.assert_absent(app, password, "closed in one of two windows")
                app.send("choose")
                self.assertEqual(app.wait("windows")["open"], 2)
                app.send("close window")
                app.wait("window closed")
                self.wait_for_windows(app, 1)
                self.assert_absent(app, password, "one of two windows closed")
                app.send("lock")
                app.wait("locked")
                self.assert_absent(app, password, "all locked")
                app.send("unlock", password=support.scrambled(password))
                app.wait("unlocked")
                self.wait_for_windows(app, 1)
                app.send("close profile")
                app.wait("locked")
                self.assert_absent(app, password, "closed in the last window")
                app.send("keep password", password=support.scrambled(password))
                app.wait("kept")
                found, unread = scan_until_complete(lambda: app.search(password))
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

    def test_the_last_window_leaves_nothing(self):
        for windows, by_quitting, kept in ((1, False, False), (2, False, False), (2, True, False),
                                           (1, False, True)):
            with self.subTest(windows=windows, by_quitting=by_quitting, kept=kept):
                self.end_and_search(windows, by_quitting, kept)

    def end_and_search(self, windows, by_quitting, kept):
        """Freezes the program when its last window has gone, because it ends right after that."""
        password = "profile-" + secrets.token_hex(16)
        with tempfile.TemporaryDirectory(prefix="profileflow-") as directory:
            root = pathlib.Path(directory)
            app = support.Wakaba(root, PROBE).ready()
            try:
                app.create("school", password)
                if windows == 2:
                    app.send("another window")
                    self.assertEqual(app.wait("windows")["open"], 2)
                if kept:
                    app.send("keep password", password=support.scrambled(password))
                    app.wait("kept")
                if by_quitting:
                    app.send("stop")
                for _ in range(windows):
                    if not by_quitting:
                        app.send("close window")
                    app.wait("window closed")
                self.signal_all(app, signal.SIGSTOP)
                self.assertTrue(any(event["event"] == "locked" for event in app.seen))
                found, unread = scan_until_complete(lambda: app.search(password))
                self.signal_all(app, signal.SIGCONT)
                app.wait("stopped")
                self.assertEqual(app.process.wait(support.PATIENCE), 0)
                if kept:
                    self.assertTrue(found, "positive-control password was not found")
                    return
                self.assertFalse(found, f"{len(found)} retained copies")
                for path, content in support.content_of(root).items():
                    for pattern in support.forms(password).values():
                        self.assertNotIn(pattern, content, str(path))
                require_complete_scan(unread)
                print(f"last of {windows} windows closed: no submitted password found in process "
                      "tree", flush=True)
            finally:
                if app.process.poll() is None:
                    self.signal_all(app, signal.SIGKILL)
                    app.process.wait()
                app.process.stdout.close()
                app.close()

    def signal_all(self, app, number):
        for pid in app.processes():
            try:
                os.kill(pid, number)
            except ProcessLookupError:
                self.assertNotEqual(pid, app.pid, "the program had ended already")

    def wait_for_windows(self, app, count):
        end = time.monotonic() + support.PATIENCE
        while True:
            app.send("windows")
            if app.wait("windows")["open"] == count:
                return
            self.assertLess(time.monotonic(), end, "the profile is still open elsewhere")
            time.sleep(0.05)

    def assert_absent(self, app, text, stage):
        found, unread = scan_until_complete(lambda: app.search(text))
        self.assertFalse(found, f"{stage}: {len(found)} retained copies")
        require_complete_scan(unread)
        print(f"{stage}: no submitted password found in process tree", flush=True)


class SecretPage(http.server.ThreadingHTTPServer):
    """A page with words that nobody else has, and a way in that doesn't tell them."""

    def __init__(self):
        self.words = {name: f"{name}-{secrets.token_hex(16)}"
                      for name in ("address", "title", "text")}
        super().__init__(("127.0.0.1", 0), SecretPageHandler)
        threading.Thread(target=self.serve_forever, daemon=True).start()
        self.way_in = f"http://127.0.0.1:{self.server_port}/"

    def way_on(self):
        return "/go"

    def use(self, app):
        app.send("use page", address=self.way_in)

    def page(self):
        return f"""<!doctype html><title>{self.words["title"]}</title>
<link rel="icon" href="data:,">
<style>a {{ position: absolute; left: 20px; top: 80px; width: 160px; height: 30px }}</style>
<a href="/{self.words["address"]}/link">{self.words["text"]}</a>"""


class SecretPageHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        address = "/" + self.server.words.get("address", "no-such-page")
        self.send_response(302 if self.path == "/go" else 200)
        if self.path == "/go":
            self.send_header("Location", address)
        body = self.server.page() if self.path == address else \
            f"<!doctype html><title>Way in</title><a href={self.server.way_on()}>in</a>"
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body.encode())

    def log_message(self, *_):
        pass


class RefusedPage(SecretPage):
    """The way in leads to a site that the profile doesn't open."""

    def __init__(self):
        super().__init__()
        self.sites = {name: f"{name}-{secrets.token_hex(16)}.localhost"
                      for name in ("allowed", "blocked", "removed", "refused", "typed")}
        self.handle = "handle " + secrets.token_hex(6)
        # The handle itself is always in the bar.
        self.words = {**self.sites, "handle in the page": f"<span>{self.handle}"}

    def way_on(self):
        return f"http://{self.sites['refused']}:{self.server_port}/"

    def use(self, app):
        app.send("another profile", name=self.handle)
        app.wait("another created")
        app.send("use sites", address=self.way_in,
                 **{name: support.scrambled(site) for name, site in self.sites.items()})


class MemorySearch(unittest.TestCase):
    """How to look for words in the memory of all processes, and whose the copies are."""

    def assert_not_ours(self, app, words):
        """What is found counts, also when not everything could be read. Returns what couldn't."""
        left, unread = self.search(app, words)
        case = self.id().rsplit(".", 1)[1]
        for name, copies in left.items():
            print(f"{case}: {name}: {dict(copies) or 'nothing'}", flush=True)
        if not unread and not any(left.values()):
            print("Nothing is left in Alloy's memory either: this can be required now.")
        for name, copies in left.items():
            self.assertNotIn(memoryowners.OURS, copies, f"Wakaba keeps the {name}: {self.kept}")
        return unread

    def search(self, app, words):
        """How many copies of each word there are, by their owners, and what could not be read.
        Searches again as long as there is any of that. What one of the searches has found
        counts: the most copies that were there at once."""
        most = {name: collections.Counter() for name in words}
        self.kept = []
        for attempt in range(SCANS):
            if attempt:
                time.sleep(1)
            copies, unread = app.search_owners(words.values())
            for name, word in words.items():
                most[name] |= collections.Counter(copy.owner for copy in copies[word])
                self.kept += [copy for copy in copies[word] if copy.owner == memoryowners.OURS]
            if not unread:
                break
        return most, unread


class PageMemory(MemorySearch):
    """Nothing of a page that was used in every way stays in what is Wakaba's, however its place
    ends. What stays in what is Alloy's is only told, with whose it is."""

    def test_closing_the_profile(self):
        self.end_and_search("close profile")

    def test_lock_all(self):
        self.end_and_search("lock")

    def test_closing_guest(self):
        self.end_and_search("close guest", guest=True)

    def test_closing_one_of_two_windows(self):
        self.end_and_search("close window", windows=2, locks=False)

    def test_screen_lock(self):
        self.lock_the_screen()

    # The lists of sites, what is typed for them, and the page about a site that they don't let
    # open, which also names the other profiles.
    def test_sites_closing_the_profile(self):
        self.end_and_search("close profile", server=RefusedPage())

    def test_sites_lock_all(self):
        self.end_and_search("lock", server=RefusedPage())

    def test_sites_screen_lock(self):
        self.lock_the_screen(server=RefusedPage())

    def lock_the_screen(self, **more):
        if name := systemlocks.missing():
            self.skipTest(f"needs {name}")
        with systemlocks.private_logind() as env:
            names = ("DBUS_SYSTEM_BUS_ADDRESS", "DBUS_SESSION_BUS_ADDRESS")
            self.end_and_search(lambda: systemlocks.trigger(env, "logind-lock"),
                                more={name: env[name] for name in names}, **more)

    def end_and_search(self, end, guest=False, windows=1, locks=True, more=None, server=None):
        password = "profile-" + secrets.token_hex(16)
        server = server or SecretPage()
        with tempfile.TemporaryDirectory(prefix="profileflow-") as directory:
            app = support.Wakaba(pathlib.Path(directory), PROBE, more=more).ready()
            try:
                app.create("school", password)
                if guest:
                    app.send("guest")
                    app.wait("guest")
                if windows == 2:
                    app.send("another window")
                    self.assertEqual(app.wait("windows")["open"], 2)
                server.use(app)
                self.assertEqual(app.wait("used", patience=240)["problem"], "")
                # Positive control: the same search finds all of it while it is shown.
                copies, unread = self.search(app, server.words)
                for name, found in copies.items():
                    self.assertIn(memoryowners.OURS, found, f"{name} is not found in use")
                require_complete_scan(unread)
                app.send(end) if isinstance(end, str) else end()
                if windows == 2:
                    app.wait("window closed")
                # In any order.
                wanted = {"forgotten", "locked"} if locks and not guest else {"forgotten"}
                app.seen.clear()
                while not wanted <= {event["event"] for event in app.seen}:
                    app.wait_any()
                unread = self.assert_not_ours(app, server.words)
                found, missing = scan_until_complete(lambda: app.search(password))
                self.assertFalse(found, f"{len(found)} retained copies of the password")
                require_complete_scan(unread + missing)
                app.send("stop")
                app.wait("stopped")
                self.assertEqual(app.process.wait(support.PATIENCE), 0)
            finally:
                if app.process.poll() is None:
                    app.process.kill()
                    app.process.wait()
                app.process.stdout.close()
                app.close()
                server.shutdown()
                server.server_close()


if __name__ == "__main__":
    PROBE = sys.argv.pop(1)
    program = unittest.main(exit=False)
    sys.exit(proof_exit_code(program.result))
