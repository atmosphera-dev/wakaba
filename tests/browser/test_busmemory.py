# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""What is left of the address of a link that another program opened: in the memory that is
Wakaba's, on the command lines and in the environments of all its processes, and in files.

Usage: on_xserver.py --window-manager openbox test_busmemory.py <wakaba> <busprobe> [test...]
Each test has a session bus of its own. Needs dbus-daemon and busctl, and wmctrl to close a
window of the program; elsewhere it is skipped.
"""

import contextlib
import http.server
import json
import os
import pathlib
import secrets
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
import unittest

import test_profiles as support
from proofchecks import proof_exit_code, require_complete_scan
from test_profileflow_memory import MemorySearch

NAME = "app.atmosphera.Wakaba"
PROFILE = "6a1f0f58-7a3b-4c55-9e0c-1d2f3a4b5c6d"


class Site(http.server.ThreadingHTTPServer):
    """Pages whose title says which one it is. The address of the first is a secret."""

    def __init__(self):
        super().__init__(("127.0.0.1", 0), SiteHandler)
        self.asked = []
        self.word = "link" + secrets.token_hex(16)
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def address(self, path, host="127.0.0.1"):
        return f"http://{host}:{self.server_port}/{path}"

    def was_asked(self, path):
        return "/" + path in self.asked


class SiteHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.asked.append(self.path)
        title = "Other" if self.path == "/other" else "Arrived"
        body = f'<!doctype html><title>{title}</title><link rel="icon" href="data:,">'.encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


BUS = """<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <type>session</type>
  <listen>unix:tmpdir={folder}</listen>
  <servicedir>{folder}/services</servicedir>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
  </policy>
</busconfig>
"""


@contextlib.contextmanager
def session_bus(folder, environment=None):
    """The address of a session bus of our own. It starts only what is in the services of this
    folder, with this environment. The usual ones of the computer would be started, too, and the
    one for documents puts a file system into the folder that can't be removed."""
    (folder / "services").mkdir(exist_ok=True)
    (folder / "bus.conf").write_text(BUS.format(folder=folder))
    process = subprocess.Popen(
        ["dbus-daemon", f"--config-file={folder / 'bus.conf'}", "--nofork", "--print-address",
         "--nopidfile"],
        env=environment, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    try:
        yield process.stdout.readline().strip()
    finally:
        process.kill()
        process.wait()
        process.stdout.close()


def call(bus, method, *arguments):
    result = subprocess.run(
        ["busctl", f"--address={bus}", "--json=short", "--timeout=60", "call", NAME,
         "/app/atmosphera/Wakaba", f"{NAME}1", method, *arguments],
        capture_output=True, text=True, timeout=90)
    if result.returncode:
        raise AssertionError(f"{method}: {result.stderr}")
    return json.loads(result.stdout)["data"] if result.stdout.strip() else None


def open_link(bus, place, address, token=None):
    options = ["1", "activation-token", "s", token] if token else ["0"]
    call(bus, "Open", "ssa{sv}", place, address, *options)


def wait_until(condition, what, patience=support.PATIENCE):
    end = time.monotonic() + patience
    while not (found := condition()):
        if time.monotonic() > end:
            raise AssertionError(f"waited in vain for {what}")
        time.sleep(0.05)
    return found


def processes_of(program):
    """All processes that run this file, whatever their command lines say."""
    found = []
    for entry in pathlib.Path("/proc").iterdir():
        with contextlib.suppress(OSError):
            if entry.name.isdigit() and os.readlink(entry / "exe") == program:
                found.append(int(entry.name))
    return found


def told_by(pids, words):
    """Where in /proc a command line or an environment has one of the words. Unlike the memory,
    every user of the computer can read the command lines."""
    found = []
    for pid in pids:
        for what in ("cmdline", "environ"):
            with contextlib.suppress(FileNotFoundError, ProcessLookupError):
                content = pathlib.Path(f"/proc/{pid}/{what}").read_bytes()
                found += [f"{what} of {pid}: {name}" for name, word in words.items()
                          if word.encode() in content]
    return found


class Watch:
    """Looks at the command lines and environments of a program again and again, for a word that
    is only there for a moment."""

    def __init__(self, program, words):
        self.program, self.words = program, words
        self.found = set()
        self.looks = 0
        self.ending = threading.Event()
        self.thread = threading.Thread(target=self.look, daemon=True)

    def look(self):
        while not self.ending.is_set():
            # A process that is just starting can't always be read. The next look can.
            with contextlib.suppress(PermissionError):
                self.found.update(told_by(processes_of(self.program), self.words))
                self.looks += 1

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *_):
        self.ending.set()
        self.thread.join()
        # Now all of them have to be readable.
        self.found.update(told_by(processes_of(self.program), self.words))


class RunningWakaba(support.Wakaba):
    """The real program, which takes no commands. Only its processes and their memory."""

    def __init__(self, pid):
        self.pid = pid


class LinksOverTheBus(MemorySearch):
    """In the windows of a probe, which can be told what a kid does there."""

    def setUp(self):
        self.site = Site()
        self.addCleanup(self.site.server_close)
        self.addCleanup(self.site.shutdown)
        folder = tempfile.TemporaryDirectory(prefix="busmemory-")
        self.addCleanup(folder.cleanup)
        self.folder = pathlib.Path(folder.name)
        self.bus = self.enterContext(session_bus(self.folder))
        self.app = support.Wakaba(self.folder, BUS_PROBE,
                                  more={"DBUS_SESSION_BUS_ADDRESS": self.bus}).ready()
        self.addCleanup(self.end)
        for name in ("school", "home"):
            self.do("create", name=name)
            # No window has it.
            self.app.wait("locked")
        self.ids = {place[2]: place[0] for place in call(self.bus, "ListPlaces")[0]}

    def end(self):
        if self.app.process.poll() is None:
            self.app.process.kill()
            self.app.process.wait()
        self.app.process.stdout.close()
        self.app.close()

    def do(self, what, **more):
        self.app.send(what, **more)
        self.assertTrue(self.app.wait("done", patience=120, what=what)["ok"], what)

    def open(self, place, address=None):
        open_link(self.bus, self.ids.get(place, place),
                  self.site.address(self.site.word) if address is None else address)

    def close(self, name, *events):
        """Closes the selected place, and waits until it is forgotten."""
        self.app.seen.clear()
        self.app.send("close", name=name)
        while not {"forgotten", *events} <= {event["event"] for event in self.app.seen}:
            self.app.wait_any()

    def check_nothing_is_left(self):
        words = {"address": self.site.word}
        unread = self.assert_not_ours(self.app, words)
        self.check_files_and_commands(words)
        require_complete_scan(unread)

    def check_files_and_commands(self, words):
        self.assertEqual(told_by(self.app.processes(), words), [])
        for path, content in support.content_of(self.folder).items():
            for form in support.forms(self.site.word).values():
                self.assertNotIn(form, content, str(path))

    def check_it_is_found(self):
        """Positive control: the same search finds the address while it is needed."""
        copies, _ = self.search(self.app, {"address": self.site.word})
        self.assertIn("ours", copies["address"])
        self.check_files_and_commands({"address": self.site.word})

    def test_opened_in_an_unlocked_profile(self):
        self.do("choose", name="school")
        self.do("unlock")
        self.do("choose", name="No profile")
        self.open("school")
        self.do("wait for the page", name="Arrived")
        self.check_it_is_found()
        self.close("school", "locked")
        self.check_nothing_is_left()

    def test_opened_after_unlocking(self):
        self.open("school")
        self.do("wait for the lock page")
        self.check_it_is_found()
        self.do("unlock")
        self.do("wait for the page", name="Arrived")
        self.close("school", "locked")
        self.check_nothing_is_left()

    def test_opened_in_guest(self):
        self.open("guest")
        self.do("wait for the page", name="Arrived")
        self.close("Guest")
        self.check_nothing_is_left()

    def test_refused_by_the_lists_of_sites(self):
        self.do("choose", name="school")
        self.do("unlock")
        self.do("allow", site="127.0.0.1")
        self.open("school", self.site.address("", self.site.word + ".localhost"))
        self.do("wait for the refusal")
        self.check_it_is_found()
        self.close("school", "locked")
        self.assertEqual(self.site.asked, [])
        self.check_nothing_is_left()

    def test_left_behind_the_lock_page(self):
        self.open("school")
        self.do("wait for the lock page")
        self.do("choose", name="Guest")
        self.check_nothing_is_left()
        self.check_it_does_not_open("school")

    def test_left_after_another_call_has_led_on(self):
        """The call itself forgets nothing, but the kid chooses another place after it."""
        self.open("school")
        self.do("wait for the lock page")
        self.open("guest", self.site.address("other"))
        self.do("wait for the page", name="Other")
        self.check_it_is_found()
        self.do("choose", name="No profile")
        self.check_nothing_is_left()
        self.check_it_does_not_open("school")

    def test_two_links_wait_and_one_place_is_chosen(self):
        self.open("home", self.site.address("other"))
        self.do("wait for the lock page")
        self.open("school")
        self.do("wait for the lock page")
        self.do("choose", name="home")
        self.check_nothing_is_left()
        self.do("unlock")
        self.do("wait for the page", name="Other")
        self.check_it_does_not_open("school")

    def test_calls_forget_nothing(self):
        self.open("school")
        self.do("wait for the lock page")
        self.open("home", self.site.address("other"))
        self.open("school", "")
        self.do("unlock")
        self.do("wait for the page", name="Arrived")
        self.assertTrue(self.site.was_asked(self.site.word))

    def check_it_does_not_open(self, place):
        self.do("choose", name=place)
        self.do("unlock")
        # Anything that waited comes before this one.
        self.open(place, self.site.address("last"))
        wait_until(lambda: self.site.was_asked("last"), "the last page")
        self.assertFalse(self.site.was_asked(self.site.word), "the old link has opened")


class StartedWithALink(MemorySearch):
    """The real program, started with a link by hand and by the helper on the bus."""

    def setUp(self):
        self.site = Site()
        self.addCleanup(self.site.server_close)
        self.addCleanup(self.site.shutdown)
        folder = tempfile.TemporaryDirectory(prefix="busmemory-")
        self.addCleanup(folder.cleanup)
        self.folder = pathlib.Path(folder.name)
        data = self.folder / "home/.local/share/wakaba"
        (data / "profiles" / PROFILE).mkdir(parents=True)
        (data / "profiles.json").write_text(json.dumps(
            {"version": 1, "profiles": [{"id": PROFILE, "handle": "Volcano"}]}))
        services = self.folder / "services"
        services.mkdir()
        (services / f"{NAME}.service").write_text(
            f"[D-BUS Service]\nName={NAME}\nExec={PROGRAM} --dbus-service\n")
        for name in ("tmp", "run"):
            (self.folder / name).mkdir(mode=0o700)
        environment = {name: value for name, value in os.environ.items()
                       if not name.startswith("XDG_") and name != "WAYLAND_DISPLAY"}
        environment |= {
            "HOME": str(self.folder / "home"), "TMPDIR": str(self.folder / "tmp"),
            "XDG_RUNTIME_DIR": str(self.folder / "run"), "XDG_SESSION_TYPE": "x11",
            "XDG_DATA_DIRS": f"{self.folder / 'share'}:/usr/local/share:/usr/share"}
        environment.pop("DBUS_SESSION_BUS_ADDRESS", None)
        self.bus = self.enterContext(session_bus(self.folder, environment))
        self.environment = environment | {"DBUS_SESSION_BUS_ADDRESS": self.bus}
        self.started = []
        self.addCleanup(self.end)
        self.token = "token" + secrets.token_hex(16)

    def end(self):
        for pid in processes_of(PROGRAM):
            with contextlib.suppress(ProcessLookupError):
                os.kill(pid, signal.SIGKILL)
        for process in self.started:
            process.wait()
        wait_until(lambda: not processes_of(PROGRAM), "the processes to end")

    def start(self, *arguments, token=None):
        more = {"XDG_ACTIVATION_TOKEN": token} if token else {}
        process = subprocess.Popen([PROGRAM, *arguments], env=self.environment | more,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.started.append(process)
        return process

    def words(self, *names):
        every = {"address": self.site.word, "profile": PROFILE, "token": self.token}
        return {name: every[name] for name in names or every}

    def test_by_hand(self):
        self.start("--place", "guest", self.site.address(self.site.word), token=self.token)
        wait_until(lambda: self.site.was_asked(self.site.word), "the page")
        self.assertEqual(told_by(processes_of(PROGRAM), self.words()), [])

    def test_by_hand_for_a_locked_profile(self):
        self.start("--place", PROFILE, self.site.address(self.site.word), token=self.token)
        # It has its name on the bus once its window is there.
        self.wait_for_the_browser()
        self.assertEqual(told_by(processes_of(PROGRAM), self.words()), [])

    def test_by_the_helper(self):
        with Watch(PROGRAM, self.words()) as watch:
            open_link(self.bus, "guest", self.site.address(self.site.word), self.token)
            wait_until(lambda: self.site.was_asked(self.site.word), "the page")
        self.assertGreater(watch.looks, 10)
        # Not even for a moment.
        self.assertEqual(watch.found, set())

    def test_by_the_helper_for_a_locked_profile(self):
        with Watch(PROGRAM, self.words()) as watch:
            open_link(self.bus, PROFILE, self.site.address(self.site.word), self.token)
            self.wait_for_the_browser()
        self.assertGreater(watch.looks, 10)
        self.assertEqual(watch.found, set())

    def test_the_program_forgets_what_it_was_started_with(self):
        if not shutil.which("wmctrl"):
            self.skipTest("needs wmctrl")
        process = self.start("--place", "guest", self.site.address(self.site.word))
        wait_until(lambda: self.site.was_asked(self.site.word), "the page")
        first = wait_until(lambda: self.window("Arrived"), "the first window")
        self.start("--place", "none", "--new-window", self.site.address("other"))
        wait_until(lambda: self.window("Other"), "the second window")
        subprocess.run(["wmctrl", "-i", "-c", first], env=self.environment, check=True)
        wait_until(lambda: not self.window("Arrived"), "the first window to close")
        app = RunningWakaba(process.pid)
        words = self.words("address")
        # What it showed is cleared away a moment after the window.
        end = time.monotonic() + 10
        while self.search(app, words)[0]["address"]["ours"] and time.monotonic() < end:
            time.sleep(1)
        unread = self.assert_not_ours(app, words)
        for path, content in support.content_of(self.folder).items():
            self.assertNotIn(self.site.word.encode(), content, str(path))
        require_complete_scan(unread)

    def window(self, title):
        """The id of the window with this page, or nothing."""
        listed = subprocess.run(["wmctrl", "-l"], env=self.environment, capture_output=True,
                                text=True).stdout.splitlines()
        return next((line.split()[0] for line in listed if f"{title} - Wakaba" in line), None)

    def wait_for_the_browser(self):
        """Until the program itself has the name on the bus, and not the helper."""
        def has_name():
            result = subprocess.run(
                ["busctl", f"--address={self.bus}", "--json=short", "call",
                 "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                 "GetConnectionUnixProcessID", "s", NAME], capture_output=True, text=True)
            if result.returncode:
                return False
            pid = json.loads(result.stdout)["data"][0]
            command = pathlib.Path(f"/proc/{pid}/cmdline").read_bytes()
            return b"--dbus-service" not in command
        wait_until(has_name, "the browser on the bus")


if __name__ == "__main__":
    PROGRAM, BUS_PROBE = (os.path.realpath(sys.argv.pop(1)) for _ in range(2))
    missing = [name for name in ("dbus-daemon", "busctl") if not shutil.which(name)]
    if missing:
        print(f"Skipped: needs {', '.join(missing)}")
        sys.exit(77)
    program = unittest.main(exit=False)
    sys.exit(proof_exit_code(program.result))
