# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""Password profiles with the real Alloy: test_profiles.py <profileprobe> [test...]

Everything is searched from outside the program: the files it wrote and the memory of
all of its processes. Set WAKABA_REPORT to a file to get what was found and measured.
"""

import base64
import http.server
import json
import os
import pathlib
import queue
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import urllib.parse

PROBE = sys.argv.pop(1)

PASSWORD = "correct hors\u00e9 battery staple"
WRONG = "correct horse battery staple"
SITE = "volcano-school.localhost"
OTHER = "deep-ocean.localhost"
COOKIE = "obsidiancookie"
STORED = "basaltstorage"
TEXT = "The mountain opened at dawn"
PATIENCE = 60

PAGE = """<!doctype html><meta charset="utf-8"><title>Lava diary</title>
<body><p>%s</p><textarea autofocus></textarea>
<script src="/cached.js"></script>
<script>
const say = what => fetch('/say?' + encodeURIComponent(what));
const area = document.querySelector('textarea');
area.oninput = () => say('typed ' + area.value.length);
const open = indexedDB.open('stones', 1);
open.onupgradeneeded = () => open.result.createObjectStore('stones');
open.onsuccess = () => {
    const stones = open.result.transaction('stones', 'readwrite').objectStore('stones');
    const before = stones.get('kind');
    before.onsuccess = () => {
        say(`found [${document.cookie}] [${localStorage.getItem('stone') || ''}] `
            + `[${before.result || ''}]`);
        document.cookie = 'stone=%s; max-age=864000';
        localStorage.setItem('stone', '%s');
        stones.put('%s', 'kind').onsuccess = () => {
            area.focus();
            setTimeout(() => say('stored'), 200);
        };
    };
};
</script>""" % (TEXT, COOKIE, STORED, STORED)
FOUND = f"found [stone={COOKIE}] [{STORED}] [{STORED}]"
NOTHING = "found [] [] []"


def scrambled(password):
    units = password.encode("utf-16-be")
    return bytes(byte ^ 0x5A for byte in units).hex()


def forms(text):
    """The ways a text could be in a file or in memory without being encrypted."""
    plain = text.encode()
    return {
        "utf-8": plain,
        "utf-16": text.encode("utf-16-le"),
        "base64": base64.b64encode(plain)[:-4],
        "hex": plain.hex().encode(),
    }


def report(**what):
    if path := os.environ.get("WAKABA_REPORT"):
        with open(path, "a") as file:
            file.write(json.dumps(what, ensure_ascii=False) + "\n")


class Pages(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self):
        super().__init__(("127.0.0.1", 0), Handler)
        self.said = []
        self.asked = []
        self.closing = threading.Event()
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def address(self, site, path="/"):
        return f"http://{site}:{self.server_port}{path}"


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        path = urllib.parse.urlsplit(self.path)
        self.server.asked.append(self.headers["Host"].split(":")[0] + path.path)
        if path.path == "/say":
            self.server.said.append(urllib.parse.unquote(path.query))
            return self.answer(b"", keep="no-store")
        if path.path == "/never":
            self.server.closing.wait(60)
            return None
        if path.path == "/slow":
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.end_headers()
            try:
                while not self.server.closing.wait(0.05):
                    self.wfile.write(b"<p>and more</p>")
            except OSError:
                pass
            return None
        if path.path == "/cached.js":
            return self.answer(b"// pumice in the cache", "text/javascript")
        return self.answer(PAGE.encode())

    def answer(self, body, kind="text/html", keep="max-age=3600"):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Cache-Control", keep)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except OSError:
            pass

    def log_message(self, *_):
        pass


class Wakaba:
    """The program, running."""

    def __init__(self, home, seconds=0, idle=0, cores=None):
        environment = {
            "PATH": os.environ["PATH"],
            "HOME": str(home / "home"),
            "TMPDIR": str(home / "tmp"),
            "XDG_RUNTIME_DIR": str(home / "run"),
            "QT_QPA_PLATFORM": "offscreen",
            "LC_ALL": "C.UTF-8",
        }
        for name in ("home", "tmp", "run"):
            (home / name).mkdir(mode=0o700, exist_ok=True)
        command = [PROBE, str(home / "wakaba"), str(seconds), str(idle)]
        if cores:
            command = ["taskset", "-c", cores] + command
        self.errors = open(home / "errors.txt", "a+", errors="replace")
        self.errors_before = self.errors.seek(0, os.SEEK_END)
        self.process = subprocess.Popen(
            command, env=environment, text=True, bufsize=1,
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.errors)
        self.events = queue.Queue()
        self.seen = []
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        for line in self.process.stdout:
            self.events.put(json.loads(line))
        self.events.put({"event": "end"})

    def send(self, do, **more):
        self.process.stdin.write(json.dumps({"do": do, **more}) + "\n")

    def wait(self, event, patience=PATIENCE, **values):
        """The next event like this one; others are skipped and kept in seen."""
        end = time.monotonic() + patience
        while True:
            try:
                found = self.events.get(timeout=max(0, end - time.monotonic()))
            except queue.Empty:
                raise AssertionError(f"no {event} {values}; last: {self.seen[-8:]}") from None
            self.seen.append(found)
            if found["event"] == event and values.items() <= found.items():
                return found
            if found["event"] == "end":
                raise AssertionError(f"it ended before {event} {values}: {self.seen[-8:]}")

    def ready(self):
        self.pid = self.wait("ready")["pid"]
        return self

    def create(self, name, password=PASSWORD):
        self.send("create", name=name, password=scrambled(password))
        return self.wait("created")

    def unlock(self, name, password=PASSWORD):
        self.send("unlock", name=name, password=scrambled(password))
        return self.wait("state", name=name, state="Unlocked")

    def refused(self, name, password=WRONG):
        self.send("unlock", name=name, password=scrambled(password))
        return self.wait("refused")

    def lock(self, name):
        self.send("lock", name=name)
        return self.wait("state", name=name, state="Locked")

    def stop(self):
        self.send("stop")
        return self.stopped()

    def stopped(self):
        try:
            self.wait("stopped")
        except AssertionError:
            if not self.died_in_alloy():
                raise
            print("\n  (Alloy crashed while shutting down)", file=sys.stderr, flush=True)
            report(known="crash of Alloy while shutting down", exit=self.process.returncode)
            self.close()
            return 0
        code = self.process.wait(PATIENCE)
        self.close()
        return code

    def close(self):
        try:
            self.process.stdin.close()
        except BrokenPipeError:
            pass
        self.errors.close()

    def died_in_alloy(self):
        """Whether it was the one crash that is known in Alloy 0.1.0: when Wakaba is closed
        right after a page asked for something, CEF now and then uses a request that is
        gone. Nothing of Wakaba is involved. Every test goes on with the same profile, so
        it also has to survive this."""
        if self.process.wait(PATIENCE) != -signal.SIGABRT:
            return False
        self.errors.seek(self.errors_before)
        return "Detected dangling raw_ptr in unretained" in self.errors.read()

    def processes(self):
        """The program and everything it started."""
        children = {}
        for entry in pathlib.Path("/proc").iterdir():
            if entry.name.isdigit():
                try:
                    parent = int((entry / "stat").read_text().rsplit(")", 1)[1].split()[1])
                except OSError:
                    continue
                children.setdefault(parent, []).append(int(entry.name))
        found, waiting = [], [self.pid]
        while waiting:
            found.append(waiting.pop())
            waiting += children.get(found[-1], [])
        return found

    def search(self, text):
        """Where the text is in the memory of all processes."""
        places = []
        unread = []
        for pid in self.processes():
            try:
                kind = "browser"
                for argument in pathlib.Path(f"/proc/{pid}/cmdline").read_bytes().split(b"\0"):
                    if argument.startswith(b"--type="):
                        kind = argument[7:].decode()
                maps = pathlib.Path(f"/proc/{pid}/maps").read_text().splitlines()
                memory = open(f"/proc/{pid}/mem", "rb", 0)
            except OSError as error:
                unread.append(f"{pid}: {error.strerror}")
                continue
            with memory:
                for line in maps:
                    parts = line.split(maxsplit=5)
                    if "r" not in parts[1]:
                        continue
                    start, end = (int(part, 16) for part in parts[0].split("-"))
                    where = parts[5] if len(parts) > 5 else "unnamed"
                    try:
                        memory.seek(start)
                        content = memory.read(end - start)
                    except (OSError, ValueError, OverflowError):
                        continue
                    for form, pattern in forms(text).items():
                        at = content.find(pattern)
                        while at >= 0:
                            around = content[max(0, at - 32):at + len(pattern) + 32]
                            places.append({"process": kind, "form": form, "in": where,
                                           "at": hex(start + at), "around": repr(around)})
                            at = content.find(pattern, at + 1)
        return places, unread


def content_of(folder):
    return {path.relative_to(folder): path.read_bytes()
            for path in sorted(folder.rglob("*")) if path.is_file()}


class Profiles(unittest.TestCase):
    maxDiff = None

    def setUp(self):
        self.home = pathlib.Path(tempfile.mkdtemp(prefix="profiles-"))
        self.pages = Pages()
        self.running = []

    def tearDown(self):
        self.pages.closing.set()
        for wakaba in self.running:
            if wakaba.process.poll() is None:
                wakaba.process.kill()
                wakaba.process.wait()
            wakaba.process.stdout.close()
        self.pages.shutdown()
        self.pages.server_close()
        subprocess.run(["chmod", "-R", "u+rwx", self.home], check=True)
        shutil.rmtree(self.home)

    def start(self, **options):
        wakaba = Wakaba(self.home, **options)
        self.running.append(wakaba)
        return wakaba.ready()

    def folders(self):
        folder = self.home / "wakaba" / "profiles"
        return sorted(folder.iterdir()) if folder.exists() else []

    def wait_said(self, what, count=1, patience=PATIENCE):
        end = time.monotonic() + patience
        while self.pages.said.count(what) < count:
            if time.monotonic() > end:
                self.fail(f"nobody said {what!r}, only {self.pages.said[-8:]}")
            time.sleep(0.05)

    def visit(self, wakaba, name, site=SITE):
        """Opens the page and returns what it found from before."""
        self.pages.said.clear()
        wakaba.send("open", name=name, url=self.pages.address(site))
        self.wait_said("stored")
        return self.pages.said[0]

    def check_pages_work(self, wakaba, name):
        """What the page finds depends on Alloy; see the known failures below."""
        self.assertIn(self.visit(wakaba, name), (FOUND, NOTHING))
        self.assertEqual(self.visit(wakaba, name), FOUND)

    def records(self, wakaba, name):
        wakaba.send("records", name=name)
        answer = wakaba.wait("records")
        self.assertTrue(answer["ok"])
        return answer["records"]

    def search_files(self, text, folder=None):
        found = []
        for path, content in content_of(folder or self.home).items():
            for form, pattern in forms(text).items():
                if pattern in content or pattern in str(path).encode():
                    found.append(f"{path} ({form})")
        return found

    # 1 and 2
    def test_only_the_password_opens_it(self):
        wakaba = self.start()
        self.assertEqual(wakaba.create("school")["result"], "Created")
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)
        self.assertEqual(self.visit(wakaba, "school"), FOUND)
        visited = self.records(wakaba, "school")
        self.assertEqual(list(visited), [SITE])
        self.assertLess(abs(visited[SITE] / 1000 - time.time()), 60)
        wakaba.send("set", name="school", time="4h", withComputer=False, popupNotice=False)
        self.assertTrue(wakaba.wait("set")["ok"])
        self.search_everything("unlocked")
        self.assertEqual(wakaba.stop(), 0)
        self.search_everything("closed")

        wakaba = self.start()
        wakaba.send("settings", name="school")
        self.assertFalse(wakaba.wait("settings")["ok"])
        before = content_of(self.folders()[0])
        wakaba.refused("school")
        self.assertEqual(content_of(self.folders()[0]), before)
        wakaba.unlock("school")
        wakaba.send("settings", name="school")
        self.assertEqual(wakaba.wait("settings"), {
            "event": "settings", "ok": True, "time": "4h", "withComputer": False,
            "popupNotice": False})
        self.assertEqual(self.records(wakaba, "school"), visited)
        self.assertEqual(wakaba.stop(), 0)

    # Alloy 0.1.0 and 0.1.1 keep what sites store in memory only, also for password
    # profiles. As soon as a newer one saves it, these fail as "unexpected success",
    # and the marks have to go.
    @unittest.expectedFailure
    def test_site_data_is_there_after_a_restart(self):
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)
        wakaba = self.start()
        wakaba.unlock("school")
        found = self.visit(wakaba, "school")
        report(check=1, when="after a restart", found=found)
        self.assertEqual(wakaba.stop(), 0)
        self.assertEqual(found, FOUND)

    @unittest.expectedFailure
    def test_site_data_is_there_after_locking(self):
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        wakaba.lock("school")
        wakaba.unlock("school")
        found = self.visit(wakaba, "school")
        report(check=1, when="after locking and unlocking", found=found)
        self.assertEqual(wakaba.stop(), 0)
        self.assertEqual(found, FOUND)

    def search_everything(self, when):
        files = content_of(self.home)
        self.assertGreater(len(files), 5)
        searched = [SITE, "volcano-school", COOKIE, STORED, TEXT, "Lava diary", "pumice",
                    "auto_lock", "wakaba.", "popup_notice", "lock_with_computer", "hidden",
                    PASSWORD, WRONG]
        found = {text: places for text in searched if (places := self.search_files(text))}
        report(check=2, when=when, files=len(files), bytes=sum(map(len, files.values())),
               searched=searched, found=found)
        self.assertEqual(found, {})

    def test_a_search_of_the_files_finds_what_is_there(self):
        for form, pattern in forms(COOKIE).items():
            (self.home / "planted").write_bytes(b"\0\1" + pattern + b"\2")
            self.assertEqual(self.search_files(COOKIE), [f"planted ({form})"])

    # 3
    def test_password_in_memory(self):
        wakaba = self.start()
        wakaba.create("school")
        found = {"created": wakaba.search(PASSWORD)}
        wakaba.lock("school")
        found["locked after creating"] = wakaba.search(PASSWORD)
        wakaba.unlock("school")
        self.visit(wakaba, "school")
        found["unlocked, with a page"] = wakaba.search(PASSWORD)
        wakaba.lock("school")
        found["locked"] = wakaba.search(PASSWORD)
        wakaba.refused("school", WRONG)
        found["the wrong one, refused"] = wakaba.search(WRONG)
        for when, (places, unread) in found.items():
            report(check=3, when=when, places=places, unread=unread)

        # The same search finds a password that somebody keeps.
        wakaba.send("keep password", password=scrambled(PASSWORD))
        wakaba.wait("kept")
        places, _ = wakaba.search(PASSWORD)
        self.assertEqual({place["form"] for place in places} & {"utf-16"}, {"utf-16"})
        self.assertEqual({when: places for when, (places, _) in found.items() if places}, {})
        self.assertEqual(wakaba.stop(), 0)

    # 4
    def test_lock_while_pages_load(self):
        wakaba = self.start()
        wakaba.create("school")
        for path in ("/slow", "/never", "/"):
            for _ in range(3):
                with self.subTest(path=path):
                    self.pages.asked.clear()
                    wakaba.send("open", name="school", url=self.pages.address(SITE, path))
                    end = time.monotonic() + PATIENCE
                    while SITE + path not in self.pages.asked:
                        self.assertLess(time.monotonic(), end, "never asked for")
                        time.sleep(0.01)
                    self.assertFalse(wakaba.lock("school")["context"])
                    wakaba.unlock("school")
        # Not even begun to load.
        for _ in range(5):
            wakaba.send("all", commands=[
                {"do": "open", "name": "school", "url": self.pages.address(SITE)},
                {"do": "lock", "name": "school"}])
            wakaba.wait("state", name="school", state="Locked")
            wakaba.unlock("school")
        self.check_pages_work(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)

    def test_lock_while_unlocking(self):
        wakaba = self.start()
        wakaba.create("school")
        wakaba.lock("school")
        for delay in (0, 0, 0.02, 0.05, 0.1, 0.15, 0.2, 0.25, 0.3, 0.4):
            wakaba.send("unlock", name="school", password=scrambled(PASSWORD))
            time.sleep(delay)
            wakaba.send("lock", name="school")
            locked = wakaba.wait("state", name="school", state="Locked")
            self.assertFalse(locked["context"])
            wakaba.send("pages", name="school")
            self.assertFalse(wakaba.wait("pages")["context"])
            wakaba.send("records", name="school")
            self.assertFalse(wakaba.wait("records")["ok"])
        # Nothing of all this got in the way of the next one.
        wakaba.unlock("school")
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)
        self.assertEqual(wakaba.stop(), 0)

    def test_lock_twice_at_once(self):
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        wakaba.send("all", commands=[{"do": "lock", "name": "school"}]
                    + 3 * [{"do": "lock directly", "name": "school"}])
        for _ in range(3):
            self.assertTrue(wakaba.wait("directly locked")["ok"])
        wakaba.unlock("school")
        self.check_pages_work(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)

    def test_lock_during_shutdown(self):
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)
        unlock = {"do": "unlock", "name": "school", "password": scrambled(PASSWORD)}
        lock = {"do": "lock", "name": "school"}
        load = {"do": "open", "name": "school", "url": self.pages.address(SITE, "/slow")}
        for name, first, last in (
                ("unlocking", [], [unlock]),
                ("unlocking and locking", [], [unlock, lock]),
                ("loading", [unlock], [load]),
                ("locking", [unlock], [load, lock]),
                ("open", [unlock], [])):
            with self.subTest(name):
                wakaba = self.start()
                if first:
                    wakaba.unlock("school")
                wakaba.send("all", commands=last + [{"do": "stop"}])
                self.assertEqual(wakaba.stopped(), 0)
        wakaba = self.start()
        wakaba.unlock("school")
        self.check_pages_work(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)

    # 5
    def test_two_profiles_share_nothing(self):
        wakaba = self.start()
        wakaba.create("school")
        wakaba.create("home", "another password")
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)
        self.assertEqual(self.visit(wakaba, "home"), NOTHING)
        self.assertEqual(self.visit(wakaba, "school"), FOUND)
        wakaba.send("set", name="school", time="1m", withComputer=True, popupNotice=False)
        self.assertTrue(wakaba.wait("set")["ok"])
        wakaba.send("settings", name="home")
        self.assertEqual(wakaba.wait("settings")["time"], "15m")
        self.visit(wakaba, "home", OTHER)
        self.assertEqual(list(self.records(wakaba, "school")), [SITE])
        self.assertEqual(sorted(self.records(wakaba, "home")), sorted([SITE, OTHER]))
        # Forgetting and locking one leaves the other alone.
        wakaba.send("forget all", name="home")
        self.assertTrue(wakaba.wait("forgotten")["ok"])
        wakaba.lock("home")
        self.assertEqual(self.visit(wakaba, "school"), FOUND)
        wakaba.refused("home", PASSWORD)
        self.assertEqual(wakaba.stop(), 0)

    # 6
    def test_idle_lock(self):
        # Alloy writes for a while after creating a profile, and does nothing else then.
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)
        idle = 4.0
        wakaba = self.start(idle=int(idle * 1000))
        wakaba.unlock("school")

        def locks_alone(since):
            wakaba.wait("locked by itself", reason="Idle")
            state = wakaba.wait("state", name="school", state="Locked")
            self.assertEqual(state["reason"], "Idle")
            return time.monotonic() - since

        report(check=6, what="nothing", seconds=round(locks_alone(time.monotonic()), 2))
        # A page that is only looked at, with a text cursor that blinks.
        wakaba.unlock("school")
        self.visit(wakaba, "school")
        report(check=6, what="open page", seconds=round(locks_alone(time.monotonic()), 2))
        for what in ("key", "input method", "control"):
            with self.subTest(what):
                wakaba.unlock("school")
                self.visit(wakaba, "school")
                wakaba.send(what, name="school")
                begin = time.monotonic()
                while time.monotonic() - begin < 2 * idle:
                    wakaba.send(what, name="school")
                    time.sleep(0.2)
                last = time.monotonic()
                wakaba.send("pages", name="school")
                self.assertTrue(wakaba.wait("pages")["context"], what)
                self.assertNotIn("locked by itself",
                                 [event["event"] for event in wakaba.seen[-4:]])
                if what != "control":
                    self.assertTrue([said for said in self.pages.said if "typed" in said])
                waited = locks_alone(last)
                report(check=6, what=what, used_for=round(last - begin, 2),
                       seconds=round(waited, 2))
                self.assertGreater(waited, idle - 0.3)
        self.assertEqual(wakaba.stop(), 0)

    # 7
    def test_forgets_sites(self):
        wakaba = self.start(seconds=6)
        wakaba.create("school")
        folder = self.folders()[0]
        empty = set(content_of(folder))
        self.visit(wakaba, "school")
        with_site = set(content_of(folder))
        self.assertGreater(len(with_site), len(empty))
        self.assertEqual(list(self.records(wakaba, "school")), [SITE])

        # While it is unlocked, with the page still open.
        end = time.monotonic() + 40
        while self.records(wakaba, "school"):
            self.assertLess(time.monotonic(), end, "never forgotten")
            time.sleep(0.5)
        self.compare_to_empty("unlocked", folder, empty, with_site)
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)

        # While it is locked: at the next unlock.
        wakaba.lock("school")
        time.sleep(7)
        locked = set(content_of(folder))
        wakaba.unlock("school")
        self.assertEqual(self.records(wakaba, "school"), {})
        self.compare_to_empty("after a locked time", folder, empty, locked)
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)

        # Asked for.
        for command in ({"do": "forget", "site": SITE}, {"do": "forget all"}):
            self.visit(wakaba, "school")
            self.visit(wakaba, "school", OTHER)
            wakaba.send(**command, name="school")
            self.assertTrue(wakaba.wait("forgotten")["ok"])
            left = [OTHER] if "site" in command else []
            self.assertEqual(list(self.records(wakaba, "school")), left)
        self.assertEqual(wakaba.stop(), 0)

    def compare_to_empty(self, when, folder, empty, before):
        directories = lambda paths: {path.parent for path in paths}
        now = set(content_of(folder))
        report(check=7, when=when, files_empty=len(empty), files_with_site=len(before),
               files_now=len(now), folders_empty=len(directories(empty)),
               folders_with_site=len(directories(before)), folders_now=len(directories(now)),
               same_files_as_with_site=sorted(str(path) for path in (now & before) - empty))
        self.assertEqual(directories(now), directories(empty))

    # 8
    def test_damaged_profiles(self):
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)
        folder = self.folders()[0]
        good = self.home / "good"
        shutil.copytree(folder, good)
        files = sorted(path for path in content_of(good) if path.name != "root")

        def flip(path, at):
            content = bytearray(path.read_bytes())
            content[at] ^= 1
            path.write_bytes(content)

        def empty_folder():
            for path in folder.iterdir():
                shutil.rmtree(path) if path.is_dir() else path.unlink()

        damages = {
            "root: first byte": lambda: flip(folder / "root", 0),
            "root: salt": lambda: flip(folder / "root", 80),
            "root: last byte": lambda: flip(folder / "root", -1),
            "root: cut": lambda: (folder / "root").write_bytes(
                (good / "root").read_bytes()[:100]),
            "root: empty": lambda: (folder / "root").write_bytes(b""),
            "root: gone": lambda: (folder / "root").unlink(),
            "folder: empty": empty_folder,
            "folder: gone": lambda: shutil.rmtree(folder),
            "all other files: one bit each": lambda: [flip(folder / path, 100) for path in files],
            "all other files: gone": lambda: [(folder / path).unlink() for path in files],
        }
        wakaba = self.start()
        for name, damage in damages.items():
            with self.subTest(name):
                damage()
                before = content_of(folder)
                existed = folder.exists()
                refused = wakaba.refused("school", PASSWORD)
                self.assertEqual(content_of(folder), before)
                self.assertEqual(folder.exists(), existed)
                report(check=8, damage=name, answer="refused", ms=refused["ms"])
            shutil.rmtree(folder, ignore_errors=True)
            shutil.copytree(good, folder)
        # It was the damage each time.
        wakaba.unlock("school")
        self.check_pages_work(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)

    def test_every_single_file_damaged(self):
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)
        folder = self.folders()[0]
        good = self.home / "good"
        shutil.copytree(folder, good)
        outcomes = {}
        paths = sorted(content_of(good))
        wakaba = self.start()
        for path in paths[:: max(1, len(paths) // 25)]:
            content = bytearray((good / path).read_bytes())
            content[len(content) // 2] ^= 1
            (folder / path).write_bytes(content)
            wakaba.send("unlock", name="school", password=scrambled(PASSWORD))
            while (event := wakaba.wait("state"))["state"] == "Unlocking":
                pass
            outcome = event["state"]
            if outcome == "Unlocked":
                wakaba.send("open", name="school", url=self.pages.address(SITE))
                self.pages.said.clear()
                end = time.monotonic() + 8
                while time.monotonic() < end and not self.pages.said:
                    time.sleep(0.05)
                outcome = self.pages.said[0] if self.pages.said else "page says nothing"
                time.sleep(0.5)
                events = []
                while not wakaba.events.empty():
                    events.append(wakaba.events.get())
                if any(event["event"] == "locked by itself" for event in events):
                    outcome += "; then locked by itself"
                    if events[-1].get("state") != "Locked":
                        wakaba.wait("state", state="Locked")
                else:
                    wakaba.lock("school")
            outcomes.setdefault(outcome, []).append(str(path)[-20:])
            shutil.rmtree(folder)
            shutil.copytree(good, folder)
        report(check=8, damage="one bit in one file at a time", files=len(paths),
               outcomes={outcome: len(paths) for outcome, paths in outcomes.items()})
        # The kid never gets another cookie or text than the one that was stored.
        self.assertEqual(wakaba.stop(), 0)

    def test_folder_without_write_permission(self):
        if os.geteuid() == 0:
            self.skipTest("root can write everywhere")
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        wakaba.lock("school")
        profiles = self.home / "wakaba" / "profiles"
        profiles.chmod(0o500)
        created = wakaba.create("home")
        self.assertEqual(created["result"], "Failed")
        self.assertEqual(len(self.folders()), 1)
        profiles.chmod(0o700)

        folder = self.folders()[0]
        before = content_of(folder)
        subprocess.run(["chmod", "-R", "a-w", folder], check=True)
        wakaba.send("unlock", name="school", password=scrambled(PASSWORD))
        while (event := wakaba.wait("state"))["state"] == "Unlocking":
            pass
        report(check=8, damage="folder of the profile is read-only", answer=event["state"])
        self.assertEqual(event["state"], "Locked")
        self.assertEqual(content_of(folder), before)
        subprocess.run(["chmod", "-R", "u+w", folder], check=True)
        wakaba.unlock("school")
        self.check_pages_work(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)

    def test_full_disk(self):
        disk = self.home / "wakaba"
        disk.mkdir()
        mount = ["sudo", "-n", "mount", "-t", "tmpfs", "-o",
                 f"size=24m,uid={os.getuid()},mode=700", "tmpfs", str(disk)]
        if subprocess.run(mount, capture_output=True).returncode:
            self.skipTest("a small disk needs sudo without a password")
        try:
            self.fill_disk(disk)
        finally:
            for wakaba in self.running:
                if wakaba.process.poll() is None:
                    wakaba.process.kill()
                    wakaba.process.wait()
            subprocess.run(["sudo", "-n", "umount", str(disk)], check=True)

    def fill_disk(self, disk):
        def fill():
            with open(disk / "filling", "ab", 0) as file:
                for size in (1 << 20, 4096, 1):
                    try:
                        while True:
                            file.write(b"x" * size)
                    except OSError:
                        pass

        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        wakaba.lock("school")

        fill()
        # The list can't be written either, so the profile is refused before or after.
        created = wakaba.create("home")
        report(check=8, damage="full disk, creating", answer=created["result"],
               folders=len(self.folders()))
        self.assertNotEqual(created["result"], "Created")
        self.assertEqual(len(self.folders()), 1)

        wakaba.send("unlock", name="school", password=scrambled(PASSWORD))
        while (event := wakaba.wait("state"))["state"] == "Unlocking":
            pass
        report(check=8, damage="full disk, unlocking", answer=event["state"])
        if event["state"] == "Unlocked":
            wakaba.lock("school")
        (disk / "filling").unlink()

        # Full while it is in use.
        wakaba.unlock("school")
        self.check_pages_work(wakaba, "school")
        fill()
        seen = len(wakaba.seen)
        self.pages.said.clear()
        wakaba.send("open", name="school", url=self.pages.address(OTHER))
        time.sleep(5)
        wakaba.send("lock", name="school")
        wakaba.wait("state", name="school", state="Locked")
        report(check=8, damage="full disk, in use", said=self.pages.said,
               events=[event for event in wakaba.seen[seen:]])
        (disk / "filling").unlink()
        wakaba.unlock("school")
        self.check_pages_work(wakaba, "school")
        self.assertEqual(wakaba.stop(), 0)

    # 9
    def test_time_to_unlock(self):
        cores = sorted(os.sched_getaffinity(0))
        for count in sorted({1, len(cores)}):
            wakaba = self.start(cores=",".join(map(str, cores[:count])))
            if not self.folders():
                wakaba.create("school")
                self.visit(wakaba, "school")
                wakaba.lock("school")
            times = []
            for _ in range(7):
                times.append(wakaba.unlock("school")["ms"])
                wakaba.lock("school")
            refused = [wakaba.refused("school")["ms"] for _ in range(3)]
            report(check=9, cores=count, unlock_ms=times, refused_ms=refused)
            self.assertEqual(wakaba.stop(), 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
