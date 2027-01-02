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

from memoryowners import copies_in, process_kind
from proofchecks import (at_rest, proof_exit_code, require_complete_scan, require_stored_outcome,
                         read_memory, scan_memory, scan_until_complete)

PASSWORD = "correct hors\u00e9 battery staple"
WRONG = "correct horse battery staple"
NEXT = "new hors\u00e9 battery staple"
BLOCKED = "obsidian-arcade.example"
ALLOWED = "basalt-academy.example"
SITE = "volcano-school.localhost"
OTHER = "deep-ocean.localhost"
COOKIE = "obsidiancookie"
STORED = "basaltstorage"
TEXT = "The mountain opened at dawn"
# What somebody wrote on the page that new tabs begin with.
START_TEXT = "Gneiss garden diary"
START_PAGE = f"<!doctype html><h1>{START_TEXT}</h1>"
PATIENCE = 60

PAGE = """<!doctype html><meta charset="utf-8"><title>Lava diary</title>
<body><p>%s</p><textarea autofocus></textarea>
<script src="/cached.js"></script>
<script>
const say = what => fetch('/say?' + encodeURIComponent(what));
function reportStored() {
    say('stored');
}
const area = document.querySelector('textarea');
area.oninput = () => say('typed ' + area.value.length);
const open = indexedDB.open('stones', 1);
open.onupgradeneeded = () => open.result.createObjectStore('stones');
open.onsuccess = () => {
    const transaction = open.result.transaction('stones', 'readwrite');
    transaction.oncomplete = reportStored;
    const stones = transaction.objectStore('stones');
    const before = stones.get('kind');
    before.onsuccess = () => {
        say(`found [${document.cookie}] [${localStorage.getItem('stone') || ''}] `
            + `[${before.result || ''}]`);
        document.cookie = 'stone=%s; max-age=864000';
        localStorage.setItem('stone', '%s');
        stones.put('%s', 'kind').onsuccess = () => {
            area.focus();
        };
    };
};
</script>""" % (TEXT, COOKIE, STORED, STORED)
FOUND = f"found [stone={COOKIE}] [{STORED}] [{STORED}]"
NOTHING = "found [] [] []"

SIGNED_IN = f"account signed in [{STORED}] [{STORED}]"
SIGNED_OUT = "account signed out [] []"
LOGIN = """<!doctype html><meta charset="utf-8"><title>School sign in</title>
<form method="post" action="/login"><input name="pupil" value="lava">
<button autofocus>Sign in</button></form>
<script>
// Keys only count once something is shown, and not already when drawing begins.
new PerformanceObserver((shown, observer) => {
    observer.disconnect();
    fetch('/say?login%20ready');
}).observe({type: 'paint', buffered: true});
</script>"""
LOGIN_COMPLETE = """<!doctype html><script>
localStorage.setItem('stone', '%s');
const open = indexedDB.open('stones', 1);
open.onupgradeneeded = () => open.result.createObjectStore('stones');
open.onsuccess = () => {
    const transaction = open.result.transaction('stones', 'readwrite');
    transaction.objectStore('stones').put('%s', 'kind');
    transaction.oncomplete = () => { open.result.close(); location.replace('/account'); };
};
</script>""" % (STORED, STORED)
ACCOUNT = """<!doctype html><meta charset="utf-8"><title>School account</title>
<h1>%s</h1><script>
const open = indexedDB.open('stones', 1);
open.onupgradeneeded = () => open.result.createObjectStore('stones');
open.onsuccess = () => {
    const get = open.result.transaction('stones').objectStore('stones').get('kind');
    get.onsuccess = () => fetch('/say?' + encodeURIComponent(
        'account %s [' + (localStorage.getItem('stone') || '') + '] [' + (get.result || '') + ']'));
};
</script>"""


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


def found_in(said):
    """The first thing a page told that it found, whatever else was heard before."""
    return next((what for what in said if what.startswith("found ")), None)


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
    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        self.server.asked.append("POST " + self.path)
        if self.path != "/login" or body != b"pupil=lava":
            self.send_error(400)
            return
        self.answer(LOGIN_COMPLETE.encode(), keep="no-store",
                    cookie=f"school={COOKIE}; HttpOnly; SameSite=Lax; Path=/; Max-Age=864000")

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
        if path.path == "/login":
            return self.answer(LOGIN.encode(), keep="no-store")
        if path.path == "/account":
            signed_in = f"school={COOKIE}" in self.headers.get("Cookie", "").split("; ")
            state = "signed in" if signed_in else "signed out"
            return self.answer((ACCOUNT % (state, state)).encode(), keep="no-store")
        return self.answer(PAGE.encode())

    def answer(self, body, kind="text/html", keep="max-age=3600", cookie=None):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Cache-Control", keep)
        self.send_header("Content-Length", str(len(body)))
        if cookie:
            self.send_header("Set-Cookie", cookie)
        self.end_headers()
        try:
            self.wfile.write(body)
        except OSError:
            pass

    def log_message(self, *_):
        pass


class Wakaba:
    """The program, running."""

    def __init__(self, home, probe, seconds=0, idle=0, cores=None, more=None):
        environment = {
            "PATH": os.environ["PATH"],
            "HOME": str(home / "home"),
            "TMPDIR": str(home / "tmp"),
            "XDG_RUNTIME_DIR": str(home / "run"),
            "QT_QPA_PLATFORM": "offscreen",
            "LC_ALL": "C.UTF-8",
            **(more or {}),
        }
        for name in ("home", "tmp", "run"):
            (home / name).mkdir(mode=0o700, exist_ok=True)
        command = [probe, str(home / "wakaba"), str(seconds), str(idle)]
        if cores:
            command = ["taskset", "-c", cores] + command
        self.errors = open(home / "errors.txt", "a+", errors="replace")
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

    def wait_any(self, patience=PATIENCE):
        """The next event, whatever it is."""
        try:
            self.seen.append(self.events.get(timeout=patience))
        except queue.Empty:
            raise AssertionError(f"nothing more happens; last: {self.seen[-8:]}") from None
        if self.seen[-1]["event"] == "end":
            raise AssertionError(f"it ended: {self.seen[-8:]}")
        return self.seen[-1]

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

    def change(self, name, current=PASSWORD, next=NEXT):
        self.send("change", name=name, password=scrambled(current), next=scrambled(next))
        return self.wait("changed")["result"]

    def lock(self, name):
        self.send("lock", name=name)
        return self.wait("state", name=name, state="Locked")

    def stop(self):
        self.send("stop")
        return self.stopped()

    def stopped(self):
        self.wait("stopped")
        code = self.process.wait(PATIENCE)
        report(check="process ended", pid=self.pid, exit=code,
               changes_lost=any(item["event"] == "changes lost" for item in self.seen))
        self.close()
        return code

    def close(self):
        try:
            self.process.stdin.close()
        except BrokenPipeError:
            pass
        self.errors.close()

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

    def memories(self, unread):
        """The kind, the mappings, the memory and its pagemap of each process."""
        for pid in self.processes():
            try:
                kind = process_kind(pathlib.Path(f"/proc/{pid}/cmdline").read_bytes())
                maps = pathlib.Path(f"/proc/{pid}/maps").read_text().splitlines()
                memory = open(f"/proc/{pid}/mem", "rb", 0)
                pagemap = open(f"/proc/{pid}/pagemap", "rb", 0)
            except OSError as error:
                unread.append(f"{pid}: {error.strerror}")
                continue
            with memory, pagemap:
                yield pid, kind, maps, memory, pagemap

    def search(self, text):
        """Where the text is in the memory of all processes."""
        places = []
        unread = []
        for pid, kind, maps, memory, pagemap in self.memories(unread):
            found, missing = scan_memory(memory, maps, forms(text), kind, pagemap)
            places.extend(found)
            unread.extend(f"{pid}: {failure}" for failure in missing)
        return places, unread

    def search_owners(self, texts):
        """The copies of each text in the memory of all processes, and whose they are."""
        copies = {text: [] for text in texts}
        unread = []
        for pid, kind, maps, memory, pagemap in self.memories(unread):
            missing = []
            for start, content, region in read_memory(memory, maps, missing, pagemap):
                for text in texts:
                    copies[text] += copies_in(content, start, region, text, kind)
            unread.extend(f"{pid}: {failure}" for failure in missing)
        return copies, unread


def files_in(folder):
    """Without reading them: one can go away just then."""
    return {path.relative_to(folder) for path in folder.rglob("*") if path.is_file()}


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

    def start(self, home=None, **options):
        wakaba = Wakaba(home or self.home, PROBE, **options)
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

    def wait_found(self):
        """Waits until the page has stored its data and returns what it found from before.

        It says both at nearly the same time, over two connections: either can be heard first.
        """
        self.wait_said("stored")
        end = time.monotonic() + PATIENCE
        while not (found := found_in(self.pages.said)):
            if time.monotonic() > end:
                self.fail(f"the page never told what it found, only {self.pages.said[-8:]}")
            time.sleep(0.05)
        return found

    def visit(self, wakaba, name, site=SITE):
        """Opens the page and returns what it found from before."""
        self.pages.said.clear()
        wakaba.send("open", name=name, url=self.pages.address(site))
        return self.wait_found()

    def check_pages_work(self, wakaba, name):
        """What the page finds depends on Alloy; see the known failures below."""
        self.assertIn(self.visit(wakaba, name), (FOUND, NOTHING))
        self.assertEqual(self.visit(wakaba, name), FOUND)

    def account(self, wakaba, name, site=SITE):
        self.pages.said.clear()
        wakaba.send("open", name=name, url=self.pages.address(site, "/account"))
        end = time.monotonic() + PATIENCE
        while not (found := [said for said in self.pages.said if said.startswith("account ")]):
            with wakaba.events.mutex:
                pending = list(wakaba.events.queue)
            self.assertLess(time.monotonic(), end, {"said": self.pages.said, "pending": pending})
            time.sleep(0.05)
        return found[-1]

    def sign_in(self, wakaba, name):
        self.pages.said.clear()
        wakaba.send("open", name=name, url=self.pages.address(SITE, "/login"))
        self.wait_said("login ready")
        wakaba.send("enter")
        self.wait_said(SIGNED_IN)
        self.assertIn("POST /login", self.pages.asked)

    def kill_browser(self, wakaba):
        children = wakaba.processes()
        wakaba.process.kill()
        self.assertEqual(wakaba.process.wait(PATIENCE), -signal.SIGKILL)
        for pid in children:
            if pid != wakaba.pid:
                try:
                    os.kill(pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
        wakaba.close()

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
        wakaba.send("set", name="school", time="4h", withComputer=False, popupNotice=False,
                    showSource=False, homeDomains=True, connectorLines=False,
                    startPage=START_PAGE, blocked=[BLOCKED], allowed=[ALLOWED, SITE])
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
            "popupNotice": False, "showSource": False, "homeDomains": True,
            "connectorLines": False, "startPage": START_PAGE, "blocked": [BLOCKED], "allowed": [ALLOWED, SITE]})
        self.assertEqual(self.records(wakaba, "school"), visited)
        self.assertEqual(wakaba.stop(), 0)

    def test_changed_password(self):
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        self.assertEqual(wakaba.change("school", current=WRONG), "WrongPassword")
        self.assertEqual(wakaba.change("school"), "Done")
        # It stays open.
        self.assertEqual(self.visit(wakaba, "school"), FOUND)
        wakaba.lock("school")
        wakaba.refused("school", PASSWORD)
        wakaba.unlock("school", NEXT)
        self.assertEqual(self.visit(wakaba, "school"), FOUND)
        self.assertEqual(wakaba.stop(), 0)

        wakaba = self.start()
        wakaba.refused("school", PASSWORD)
        wakaba.unlock("school", NEXT)
        self.assertEqual(self.visit(wakaba, "school"), FOUND)
        self.assertEqual(wakaba.stop(), 0)
        for path, content in content_of(self.home / "wakaba").items():
            for password in (PASSWORD, NEXT):
                for pattern in forms(password).values():
                    self.assertNotIn(pattern, content, str(path))

    def test_lock_while_the_password_changes(self):
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        now = PASSWORD
        for turn, delay in enumerate((0, 0.05, 0.1, 0.2, 0.3, 0.5)):
            following = f"{NEXT} {turn}"
            wakaba.seen.clear()
            wakaba.send("change", name="school", password=scrambled(now),
                        next=scrambled(following))
            time.sleep(delay)
            wakaba.lock("school")
            ended = next(item for item in wakaba.seen if item["event"] == "changed")
            report(check="lock while the password changes", delay=delay, ended=ended)
            self.assertIn(ended["result"], ("Done", "Failed"))
            was, now = (now, following) if ended["result"] == "Done" else (following, now)
            wakaba.refused("school", was)
            wakaba.unlock("school", now)
        self.assertEqual(self.visit(wakaba, "school"), FOUND)
        self.assertEqual(wakaba.stop(), 0)

    # These were expected failures before Alloy 0.2.1 persisted site stores.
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

    def test_sign_in_survives_quit_lock_and_site_deletion(self):
        wakaba = self.start()
        self.assertEqual(wakaba.create("school")["result"], "Created")
        self.assertEqual(self.account(wakaba, "school"), SIGNED_OUT)
        self.sign_in(wakaba, "school")
        self.search_everything("signed in")
        wakaba.lock("school")
        self.search_everything("locked after signing in")
        wakaba.unlock("school")
        self.assertEqual(self.account(wakaba, "school"), SIGNED_IN)
        report(check="sign-in", when="lock and unlock", found=SIGNED_IN)
        self.assertEqual(wakaba.stop(), 0)
        self.search_everything("quit after signing in")

        wakaba = self.start()
        before = content_of(self.folders()[0])
        wakaba.refused("school")
        self.assertEqual(content_of(self.folders()[0]), before)
        wakaba.unlock("school")
        self.assertEqual(self.account(wakaba, "school"), SIGNED_IN)
        report(check="sign-in", when="quit, restart, wrong password, unlock", found=SIGNED_IN)
        self.visit(wakaba, "school", OTHER)
        wakaba.send("forget", name="school", site=SITE)
        self.assertTrue(wakaba.wait("forgotten")["ok"])
        self.assertEqual(list(self.records(wakaba, "school")), [OTHER])
        self.assertEqual(self.account(wakaba, "school"), SIGNED_OUT)
        self.assertEqual(self.visit(wakaba, "school", OTHER), FOUND)
        self.assertEqual(wakaba.stop(), 0)
        self.search_everything("site deleted, then quit")

        wakaba = self.start()
        wakaba.unlock("school")
        self.assertEqual(self.account(wakaba, "school"), SIGNED_OUT)
        self.assertEqual(self.visit(wakaba, "school", OTHER), FOUND)
        report(check="sign-in", when="deleted site, restart and unlock", found=SIGNED_OUT,
               other_site=FOUND)
        self.assertEqual(wakaba.stop(), 0)

    def test_sign_in_survives_a_kill_after_stores_settle(self):
        wakaba = self.start()
        wakaba.create("school")
        self.sign_in(wakaba, "school")
        # Cookies save after about one second, localStorage after about five.
        # This waits for that documented window; it is not a speed assertion.
        time.sleep(7)
        self.kill_browser(wakaba)
        self.search_everything("killed after signing in")
        wakaba = self.start()
        wakaba.unlock("school")
        self.assertEqual(self.account(wakaba, "school"), SIGNED_IN)
        report(check="sign-in", when="kill after stores settle, restart and unlock",
               found=SIGNED_IN)
        self.assertEqual(wakaba.stop(), 0)

    def test_completed_indexeddb_sign_in_data_survives_an_immediate_kill(self):
        wakaba = self.start()
        wakaba.create("school")
        self.sign_in(wakaba, "school")
        self.kill_browser(wakaba)
        wakaba = self.start()
        wakaba.unlock("school")
        found = self.account(wakaba, "school")
        self.assertRegex(found, rf"^account signed (in|out) \[({STORED})?\] \[{STORED}\]$")
        report(check="sign-in", when="immediate kill after committed IndexedDB", found=found)
        self.assertEqual(wakaba.stop(), 0)

    def test_sign_in_is_not_replaced_by_empty_storage_on_a_full_disk(self):
        image, disk = self.home / "disk.img", self.home / "wakaba"
        disk.mkdir()
        subprocess.run(["truncate", "-s", "48M", str(image)], check=True)
        formatter = shutil.which("mkfs.ext4", path=os.environ["PATH"] + ":/usr/sbin:/sbin")
        self.assertIsNotNone(formatter, "the ext4 fixture needs e2fsprogs")
        subprocess.run([formatter, "-q", "-F", "-m", "0", str(image)], check=True)
        mounted = subprocess.run(["sudo", "-n", "mount", "-o", "loop", str(image), str(disk)],
                                 capture_output=True)
        if mounted.returncode:
            self.skipTest("a small ext4 disk needs sudo without a password")
        try:
            subprocess.run(["sudo", "-n", "chown", f"{os.getuid()}:{os.getgid()}", str(disk)],
                           check=True)
            wakaba = self.start()
            wakaba.create("school")
            self.sign_in(wakaba, "school")
            wakaba.lock("school")
            wakaba.unlock("school")
            self.assertEqual(self.account(wakaba, "school"), SIGNED_IN)
            self.fill_filesystem(disk)
            self.check_full_disk_response(wakaba)
            (disk / "filling").unlink()
            wakaba.send("pages", name="school")
            if wakaba.wait("pages")["context"]:
                wakaba.lock("school")
            elif [event for event in wakaba.seen if event["event"] == "state"][-1]["state"] != "Locked":
                wakaba.wait("state", name="school", state="Locked")
            wakaba.unlock("school")
            self.assertEqual(self.account(wakaba, "school"), SIGNED_IN)
            self.assertEqual(wakaba.stop(), 0)
            wakaba = self.start()
            wakaba.unlock("school")
            self.assertEqual(self.account(wakaba, "school"), SIGNED_IN)
            report(check="sign-in", when="disk freed, restart and unlock", found=SIGNED_IN)
            self.assertEqual(wakaba.stop(), 0)
        finally:
            for wakaba in self.running:
                if wakaba.process.poll() is None:
                    wakaba.process.kill()
                    wakaba.process.wait()
            subprocess.run(["sudo", "-n", "umount", str(disk)], check=True)

    def check_full_disk_response(self, wakaba):
        """A pending read or an explicit refusal is allowed, never empty old data.

        Each reply is handled by Wakaba's UI event loop while the disk is full.
        This checks event processing, not an elapsed-time ceiling.
        """
        self.pages.said.clear()
        wakaba.send("open", name="school", url=self.pages.address(SITE, "/account"))
        answers = []
        for _ in range(3):
            wakaba.send("pages", name="school")
            answers.append(wakaba.wait("pages"))
            time.sleep(0.2)
        accounts = [said for said in self.pages.said if said.startswith("account ")]
        self.assertTrue(all(said == SIGNED_IN for said in accounts), accounts)
        states = [event for event in wakaba.seen if event["event"] == "state"]
        if states[-1]["state"] == "Locked":
            self.assertEqual(states[-1]["reason"], "Trouble")
            self.assertFalse(answers[-1]["context"])
        report(check="sign-in", when="disk full, UI still answers", replies=answers,
               account=accounts, state=states[-1],
               changes_lost=any(event["event"] == "changes lost" for event in wakaba.seen))

    def test_network_process_end_shows_our_page(self):
        wakaba = self.start()
        wakaba.create("school")
        for name in ("", "school"):
            for later in (False, True):
                with self.subTest(profile=name, later=later):
                    self.check_network_process_end(wakaba, name, later)
        self.assertEqual(wakaba.stop(), 0)

    def check_network_process_end(self, wakaba, name, later):
        if later:
            self.pages.said.clear()
            wakaba.send("open", name=name, url=self.pages.address(SITE, "/login"))
            self.wait_said("login ready")
        self.pages.asked.clear()
        address = self.pages.address(SITE, "/never")
        wakaba.send("navigate" if later else "open", name=name, url=address)
        end = time.monotonic() + PATIENCE
        while SITE + "/never" not in self.pages.asked:
            self.assertLess(time.monotonic(), end, self.pages.asked)
            time.sleep(0.05)
        network = []
        for pid in wakaba.processes():
            try:
                arguments = pathlib.Path(f"/proc/{pid}/cmdline").read_bytes()
            except FileNotFoundError:
                continue
            if b"--utility-sub-type=network.mojom.NetworkService" in arguments:
                network.append(pid)
        self.assertEqual(len(network), 1)
        os.kill(network[0], signal.SIGKILL)
        while True:
            wakaba.send("page")
            page = wakaba.wait("page")
            if page["own"] and page["title"] == "No answer" and not page["loading"]:
                break
            self.assertLess(time.monotonic(), end, page)
            time.sleep(0.05)
        self.assertEqual(page["address"], address)
        report(check="network process ends", profile=name or "no profile", later=later, page=page)

    def search_everything(self, when):
        files = content_of(self.home)
        self.assertGreater(len(files), 5)
        searched = [SITE, "volcano-school", COOKIE, STORED, TEXT, "Lava diary", "pumice",
                    "auto_lock", "wakaba.", "popup_notice", "lock_with_computer", "hidden",
                    "site_lists", "home_domains", "connector_lines", "start_page", START_TEXT,
                    BLOCKED, ALLOWED, PASSWORD, WRONG]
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
        # A page's process can be just ending when its profile was locked.
        search = lambda text: scan_until_complete(lambda: wakaba.search(text))
        wakaba.create("school")
        found = {"created": search(PASSWORD)}
        wakaba.lock("school")
        found["locked after creating"] = search(PASSWORD)
        wakaba.unlock("school")
        self.visit(wakaba, "school")
        found["unlocked, with a page"] = search(PASSWORD)
        wakaba.lock("school")
        found["locked"] = search(PASSWORD)
        wakaba.refused("school", WRONG)
        found["the wrong one, refused"] = search(WRONG)
        for when, (places, unread) in found.items():
            report(check=3, when=when, places=places, unread=unread)

        # The same search finds a password that somebody keeps.
        wakaba.send("keep password", password=scrambled(PASSWORD))
        wakaba.wait("kept")
        places, _ = search(PASSWORD)
        self.assertEqual({place["form"] for place in places} & {"utf-16"}, {"utf-16"})
        self.assertEqual({when: places for when, (places, _) in found.items() if places}, {})
        require_complete_scan({when: unread for when, (_, unread) in found.items() if unread})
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
        # Explicit deletion uses the real policy, not a race against six-second decay.
        wakaba = self.start()
        wakaba.create("school")
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)
        self.assertEqual(self.visit(wakaba, "school", OTHER), NOTHING)
        wakaba.send("forget", name="school", site=SITE)
        self.assertTrue(wakaba.wait("forgotten")["ok"])
        self.assertEqual(list(self.records(wakaba, "school")), [OTHER])
        self.assertEqual(self.visit(wakaba, "school", OTHER), FOUND)
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)
        wakaba.send("forget all", name="school")
        self.assertTrue(wakaba.wait("forgotten")["ok"])
        self.assertEqual(self.records(wakaba, "school"), {})
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)
        self.assertEqual(self.visit(wakaba, "school", OTHER), NOTHING)
        self.assertEqual(wakaba.stop(), 0)

    def test_site_decay(self):
        wakaba = self.start(seconds=6)
        wakaba.create("school")
        folder = self.folders()[0]
        empty = at_rest(lambda: files_in(folder), PATIENCE)
        self.visit(wakaba, "school")
        with_site = files_in(folder)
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
        locked = files_in(folder)
        wakaba.unlock("school")
        self.assertEqual(self.records(wakaba, "school"), {})
        self.compare_to_empty("after a locked time", folder, empty, locked)
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)

        self.assertEqual(wakaba.stop(), 0)

    def receipt(self, wakaba, event, **values):
        """Identified receipts may precede the receipt a test was waiting for."""
        for item in wakaba.seen:
            if item["event"] == event and values.items() <= item.items():
                return item
        return wakaba.wait(event, **values)

    def collision_profile(self, label, beta=True):
        home = self.home / label
        home.mkdir()
        wakaba = self.start(home=home)
        wakaba.create("school")
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)
        if beta:
            self.assertEqual(self.visit(wakaba, "school", OTHER), NOTHING)
        return wakaba

    def deletion_command(self, kind, token, site=SITE, raw=False):
        command = {"do": "forget all" if kind == "all" else "forget",
                   "name": "school", "token": token}
        if raw:
            command["do"] = "raw " + command["do"]
            command["url"] = self.pages.address(site)
        else:
            command["site"] = site
        return command

    def test_forget_requests_collide(self):
        # And what Alloy answers to the second one, if nobody asks again.
        ok, cancelled, conflict = 0, 1, 3
        orders = [("one", "one", SITE, cancelled), ("one", "one", OTHER, ok),
                  ("one", "all", SITE, ok), ("all", "one", SITE, cancelled),
                  ("all", "all", SITE, conflict)]
        for raw in (True, False):
            for index, (first, second, site, answer) in enumerate(orders):
                with self.subTest(raw=raw, first=first, second=second, site=site):
                    wakaba = self.collision_profile(f"ordered-{raw}-{index}")
                    wakaba.send("all", commands=[
                        self.deletion_command(first, "first", raw=raw),
                        self.deletion_command(second, "second", site, raw=raw)])
                    event = "raw forgotten" if raw else "forgotten"
                    a = self.receipt(wakaba, event, token="first")
                    b = self.receipt(wakaba, event, token="second")
                    if raw:
                        self.assertTrue(self.receipt(wakaba, "raw accepted", token="first")["ok"])
                        self.assertTrue(self.receipt(wakaba, "raw accepted", token="second")["ok"])
                        self.assertEqual(a["result"], ok)
                        self.assertEqual(b["result"], answer)
                    else:
                        self.assertTrue(a["ok"])
                        self.assertTrue(b["ok"])
                    left = [OTHER] if first == second == "one" and site == SITE else []
                    self.assertEqual(list(self.records(wakaba, "school")), left)
                    if left:
                        self.assertEqual(self.visit(wakaba, "school", OTHER), FOUND)
                    else:
                        self.assertEqual(self.visit(wakaba, "school", OTHER), NOTHING)
                    self.assertEqual(self.visit(wakaba, "school"), NOTHING)
                    report(check="ordered deletion", raw=raw, first=first, second=second,
                           site=site, replies=[a, b], records=left)
                    self.assertEqual(wakaba.stop(), 0)

    def arm_retirement(self, wakaba, commands):
        wakaba.send("on close", view=0, commands=commands)
        self.assertTrue(wakaba.wait("hook armed")["ok"])

    def test_decay_and_forget_collide(self):
        for decay_first in (True, False):
            for kind in ("one", "all"):
                with self.subTest(decay_first=decay_first, kind=kind):
                    wakaba = self.collision_profile(f"decay-{decay_first}-{kind}", beta=False)
                    if decay_first:
                        self.arm_retirement(wakaba, [
                            {"do": "decay", "name": "school", "seconds": 604800},
                            self.deletion_command("one", "expired control", raw=True),
                            self.deletion_command(kind, "explicit")])
                        wakaba.send("decay", name="school", seconds=1)
                        self.assertTrue(self.receipt(wakaba, "decay set", seconds=1)["ok"])
                    else:
                        self.arm_retirement(wakaba, [
                            {"do": "decay", "name": "school", "seconds": 1}])
                        wakaba.send(**self.deletion_command(kind, "explicit"))
                    self.receipt(wakaba, "close hook")
                    if decay_first:
                        expired = self.receipt(wakaba, "raw forgotten", token="expired control")
                        self.assertEqual(expired["result"], 4)  # SDK NotFound is mapped to IO.
                    self.assertTrue(self.receipt(wakaba, "forgotten", token="explicit")["ok"])
                    if not decay_first:
                        self.assertTrue(self.receipt(wakaba, "decay set", seconds=1)["ok"])
                        wakaba.send("decay", name="school", seconds=604800)
                    self.assertTrue(self.receipt(wakaba, "decay set", seconds=604800)["ok"])
                    self.assertEqual(self.records(wakaba, "school"), {})
                    self.assertEqual(self.visit(wakaba, "school"), NOTHING)
                    report(check="decay/deletion collision", decay_first=decay_first, kind=kind,
                           events=wakaba.seen)
                    self.assertEqual(wakaba.stop(), 0)

    def test_other_site_during_forgetting(self):
        for action in ("open", "navigate"):
            for order in ("before", "during", "after"):
                with self.subTest(action=action, order=order):
                    wakaba = self.collision_profile(f"other-{action}-{order}")
                    command = {"do": action, "name": "school", "url": self.pages.address(OTHER)}
                    deletion = self.deletion_command("one", "delete A")
                    self.pages.said.clear()
                    if order == "before":
                        wakaba.send("all", commands=[command, deletion])
                    elif order == "during":
                        self.arm_retirement(wakaba, [command])
                        wakaba.send(**deletion)
                        self.receipt(wakaba, "close hook")
                    else:
                        wakaba.send(**deletion)
                    self.assertTrue(self.receipt(wakaba, "forgotten", token="delete A")["ok"])
                    if order == "after":
                        wakaba.send(**command)
                    self.assertEqual(self.wait_found(), FOUND)
                    self.assertEqual(list(self.records(wakaba, "school")), [OTHER])
                    self.other_site_survives_lock(wakaba)
                    report(check="other site during deletion", action=action, order=order,
                           said=self.pages.said, asked=self.pages.asked)
                    self.assertEqual(wakaba.stop(), 0)

    def test_other_site_during_decay(self):
        for action in ("open", "navigate"):
            with self.subTest(action=action):
                # A is the only eligible record. B is created from A's close
                # callback, and the short policy is removed before later checks.
                wakaba = self.collision_profile(f"other-decay-{action}", beta=False)
                self.arm_retirement(wakaba, [
                    {"do": "decay", "name": "school", "seconds": 604800},
                    {"do": action, "name": "school", "url": self.pages.address(OTHER)}])
                self.pages.said.clear()
                wakaba.send("decay", name="school", seconds=1)
                self.assertTrue(self.receipt(wakaba, "decay set", seconds=1)["ok"])
                self.receipt(wakaba, "close hook")
                self.assertTrue(self.receipt(wakaba, "decay set", seconds=604800)["ok"])
                self.assertEqual(self.wait_found(), NOTHING)
                self.assertEqual(list(self.records(wakaba, "school")), [OTHER])
                self.assertEqual(self.visit(wakaba, "school", OTHER), FOUND)
                self.other_site_survives_lock(wakaba)
                report(check="other site during decay", action=action,
                       events=wakaba.seen, said=self.pages.said, asked=self.pages.asked)
                self.assertEqual(wakaba.stop(), 0)

    def other_site_survives_lock(self, wakaba):
        """Deletion must preserve B's durable stores, not just renderer caches."""
        wakaba.lock("school")
        wakaba.unlock("school")
        self.assertEqual(list(self.records(wakaba, "school")), [OTHER])
        self.assertEqual(self.visit(wakaba, "school", OTHER), FOUND)

    def compare_to_empty(self, when, folder, empty, before):
        directories = lambda paths: {path.parent for path in paths}
        now = at_rest(lambda: files_in(folder), PATIENCE)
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

    def damage_site(self, before):
        """One bit in each file of the site that was visited since then."""
        folder = self.folders()[0]
        known = {path.parent for path in before}
        damaged = [path for path in content_of(folder) if path.parent not in known]
        self.assertTrue(damaged)
        for path in damaged:
            content = bytearray((folder / path).read_bytes())
            content[len(content) // 2] ^= 1
            (folder / path).write_bytes(content)

    def check_forgetting_a_damaged_site(self, wakaba):
        self.assertIn(SITE, self.records(wakaba, "school"))
        wakaba.send("forget", name="school", site=SITE)
        self.assertTrue(wakaba.wait("forgotten")["ok"])
        self.assertNotIn(SITE, self.records(wakaba, "school"))
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)
        self.assertEqual(self.visit(wakaba, "school"), FOUND)

    def test_damage_costs_one_site(self):
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school", OTHER)
        self.assertEqual(wakaba.stop(), 0)
        before = content_of(self.folders()[0])
        wakaba = self.start()
        wakaba.unlock("school")
        self.assertEqual(self.visit(wakaba, "school"), NOTHING)
        self.assertEqual(wakaba.stop(), 0)
        self.damage_site(before)

        wakaba = self.start()
        wakaba.unlock("school")
        self.assertEqual(sorted(self.records(wakaba, "school")), sorted([SITE, OTHER]))
        self.assertEqual(self.visit(wakaba, "school", OTHER), FOUND)
        self.pages.said.clear()
        wakaba.send("open", name="school", url=self.pages.address(SITE))
        end = time.monotonic() + PATIENCE
        while (page := self.page(wakaba))["title"] != "Damaged site records" or page["loading"]:
            self.assertLess(time.monotonic(), end, page)
            time.sleep(0.05)
        # It says so once, and doesn't go on trying.
        for _ in range(30):
            time.sleep(0.1)
            page = self.page(wakaba)
            self.assertEqual(page["title"], "Damaged site records")
            self.assertTrue(page["own"])
            self.assertFalse(page["loading"])
        self.assertEqual(self.pages.said, [])
        # Locking and unlocking doesn't help it, and does no harm.
        wakaba.lock("school")
        wakaba.unlock("school")
        self.check_forgetting_a_damaged_site(wakaba)
        self.assertEqual(self.visit(wakaba, "school", OTHER), FOUND)
        self.assertNotIn("changes lost", [event["event"] for event in wakaba.seen])
        self.assertEqual(wakaba.stop(), 0)

    def page(self, wakaba):
        wakaba.send("page")
        return wakaba.wait("page")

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
            state = outcome
            observation = None
            locked_itself = False
            if outcome == "Unlocked":
                self.pages.said.clear()
                wakaba.send("open", name="school", url=self.pages.address(SITE))
                end = time.monotonic() + 8
                while time.monotonic() < end and not self.pages.said:
                    time.sleep(0.05)
                outcome = self.pages.said[0] if self.pages.said else "page says nothing"
                observation = self.pages.said[0] if self.pages.said else None
                time.sleep(0.5)
                events = []
                while not wakaba.events.empty():
                    events.append(wakaba.events.get())
                if any(event["event"] == "locked by itself" for event in events):
                    locked_itself = True
                    outcome += "; then locked by itself"
                    if events[-1].get("state") != "Locked":
                        wakaba.wait("state", state="Locked")
                else:
                    if observation is None:
                        # The damage costs this site only.
                        self.check_forgetting_a_damaged_site(wakaba)
                        outcome = observation = "site refused, forgotten and new"
                    wakaba.lock("school")
            if observation != "site refused, forgotten and new":
                require_stored_outcome(state, observation, FOUND, locked_itself)
            outcomes.setdefault(outcome, []).append(str(path)[-20:])
            shutil.rmtree(folder)
            shutil.copytree(good, folder)
        report(check=8, damage="one bit in one file at a time", files=len(paths),
               outcomes={outcome: len(paths) for outcome, paths in outcomes.items()})
        # The kid never gets another cookie or text than the one that was stored.
        self.assertEqual(wakaba.stop(), 0)

    def test_read_only_folder_refuses_writes_without_losing_sign_in(self):
        if os.geteuid() == 0:
            self.skipTest("root can write everywhere")
        wakaba = self.start()
        wakaba.create("school")
        self.sign_in(wakaba, "school")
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
        self.assertIn(event["state"], ("Locked", "Unlocked"))
        self.assertEqual(content_of(folder), before)
        if event["state"] == "Unlocked":
            seen = len(wakaba.seen)
            self.pages.said.clear()
            wakaba.send("open", name="school", url=self.pages.address(SITE, "/account"))
            wakaba.wait("locked by itself", reason="Trouble")
            locked = wakaba.wait("state", name="school", state="Locked", reason="Trouble")
            self.assertFalse(locked["context"])
            self.assertIn("changes lost", [item["event"] for item in wakaba.seen[seen:]])
            accounts = [said for said in self.pages.said if said.startswith("account ")]
            self.assertTrue(all(said == SIGNED_IN for said in accounts), accounts)
            report(check=8, damage="read-only folder, first use", state=locked,
                   account=accounts, changes_lost=True)
        self.assertEqual(content_of(folder), before)
        subprocess.run(["chmod", "-R", "u+w", folder], check=True)
        wakaba.unlock("school")
        self.assertEqual(self.account(wakaba, "school"), SIGNED_IN)
        self.assertEqual(wakaba.stop(), 0)
        wakaba = self.start()
        wakaba.unlock("school")
        self.assertEqual(self.account(wakaba, "school"), SIGNED_IN)
        report(check=8, damage="read-only folder, permissions restored and restart",
               account=SIGNED_IN, bytes_preserved=True)
        self.assertEqual(wakaba.stop(), 0)

    def test_full_disk(self):
        disk = self.home / "wakaba"
        disk.mkdir()
        # Leave room to establish the native stores before deliberately filling it.
        # In Alloy 0.3.1 IndexedDB refuses the old 24 MB fixture before any filler.
        mount = ["sudo", "-n", "mount", "-t", "tmpfs", "-o",
                 f"size=48m,uid={os.getuid()},mode=700", "tmpfs", str(disk)]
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

    @staticmethod
    def fill_filesystem(disk):
        with open(disk / "filling", "ab", 0) as file:
            for size in (1 << 20, 4096, 1):
                try:
                    while True:
                        file.write(b"x" * size)
                except OSError:
                    pass

    def fill_disk(self, disk):
        wakaba = self.start()
        wakaba.create("school")
        self.visit(wakaba, "school")
        wakaba.lock("school")

        self.fill_filesystem(disk)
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
        self.fill_filesystem(disk)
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
    PROBE = sys.argv.pop(1)
    program = unittest.main(verbosity=2, exit=False)
    sys.exit(proof_exit_code(program.result))
