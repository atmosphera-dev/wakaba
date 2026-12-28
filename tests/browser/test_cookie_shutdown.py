#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fresh cookies across orderly shutdown, without a previously saved-cookie baseline.

Run inside the assigned guest:
  test_cookie_shutdown.py <profileprobe> <workspace> [--repeats 8]
The optional kernel trace collector is separate; this test never requests a flush.
"""
import argparse
import http.server
import json
import os
from pathlib import Path
import queue
import shutil
import subprocess
import sys
import threading
import time
import traceback
import urllib.parse

DELAYS = (0, 50, 200, 500, 900)
TRANSITIONS = ("quit", "lock", "last-page-quit", "locking-quit", "unlocking-quit")
METHODS = ("script", "answer")
SITE = "volcano-school.localhost"
PATIENCE = 60


def cases(repeats, delays=DELAYS):
    """Interleave methods/transitions; every cell has equal loaded/unloaded repeats."""
    return [dict(method=method, transition=transition, delay_ms=delay, loaded=bool(repeat % 2),
                 repeat=repeat)
            for repeat in range(repeats)
            for delay in delays for transition in TRANSITIONS for method in METHODS]


def expected_cookie(method, value):
    return ("stone=" if method == "script" else "school=") + value


def readback_matches(method, value, readback):
    return (readback["http_cookie"] == expected_cookie(method, value)
            and readback["local"] == value and readback["indexed"] == value
            and readback["document_cookie"] == (expected_cookie(method, value)
                                                if method == "script" else ""))


class Journal:
    def __init__(self, path):
        self.file = path.open("a", buffering=1)
        self.lock = threading.Lock()

    def event(self, event, **values):
        entry = dict(event=event, mono_ns=time.monotonic_ns(), **values)
        with self.lock:
            self.file.write(json.dumps(entry) + "\n")
        return entry

    def close(self):
        self.file.close()


class Site(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self):
        super().__init__(("127.0.0.1", 0), Handler)
        self.answers = queue.Queue()
        self.journal = None
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def address(self, action, value, method):
        return f"http://{SITE}:{self.server_port}/{action}/{value}?method={method}"

    def wait(self, event):
        end = time.monotonic() + PATIENCE
        while True:
            answer = self.answers.get(timeout=max(0, end - time.monotonic()))
            if answer["event"] == event:
                return answer


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def answer(self, content, kind="text/html", cookie=None):
        body = content.encode()
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        if cookie:
            self.send_header("Set-Cookie", cookie)
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_POST(self):
        if not self.path.startswith("/event/"):
            return self.send_error(404)
        entry = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        observed = self.server.journal.event("page_" + entry["event"], detail=entry)
        self.server.answers.put(dict(entry, observed_ns=observed["mono_ns"]))
        self.answer("")

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path)
        parts = path.path.strip("/").split("/")
        if len(parts) != 2:
            return self.answer("")
        action, value = parts
        method = urllib.parse.parse_qs(path.query)["method"][0]
        prelude = f"""<!doctype html><meta charset="utf-8"><script>
const value={json.dumps(value)}, method={json.dumps(method)};
const report=(event, more={{}})=>fetch('/event/'+value, {{
  method:'POST', credentials:'omit', body:JSON.stringify({{event, value, ...more}})
}});
const cookie=()=>fetch('/cookie/'+value+'?method='+method).then(r=>r.json());
"""
        if action == "prepare":
            return self.answer(prelude + """
localStorage.setItem('stone', value);
const open=indexedDB.open('fresh-cookie-shutdown', 1);
open.onupgradeneeded=()=>open.result.createObjectStore('stones');
open.onerror=()=>report('error', {error:String(open.error)});
open.onsuccess=()=>{
  const tx=open.result.transaction('stones','readwrite');
  tx.objectStore('stones').put(value,'kind');
  tx.oncomplete=()=>{open.result.close(); report('ready');};
  tx.onerror=()=>report('error', {error:String(tx.error)});
};
</script>""")
        if action == "write":
            header = (f"school={value}; HttpOnly; SameSite=Lax; Path=/; Max-Age=864000"
                      if method == "answer" else None)
            return self.answer(prelude + """
(async()=>{
  if(method==='script') {
    document.cookie='stone='+value+'; Max-Age=864000; Path=/; SameSite=Lax';
    report('seen', {http_cookie:document.cookie, document_cookie:document.cookie,
                   confirmation:'document.cookie'});
  } else {
    const observed=await cookie();
    report('seen', {http_cookie:observed.http_cookie, document_cookie:document.cookie,
                   confirmation:'authenticated request'});
  }
})();
</script>""", cookie=header)
        if action == "cookie":
            return self.answer(json.dumps(dict(http_cookie=self.headers.get("Cookie", ""))),
                               "application/json")
        if action == "read":
            # The cookie was supplied by the request, not rewritten by this page.
            incoming = json.dumps(self.headers.get("Cookie", ""))
            return self.answer(prelude + f"const incoming={incoming};\n" + """
const open=indexedDB.open('fresh-cookie-shutdown',1);
open.onsuccess=()=>{
  if(!open.result.objectStoreNames.contains('stones')) {
    report('read', {http_cookie:incoming, document_cookie:document.cookie,
      local:localStorage.getItem('stone'), indexed:null});
    return;
  }
  const get=open.result.transaction('stones').objectStore('stones').get('kind');
  get.onsuccess=()=>report('read', {http_cookie:incoming, document_cookie:document.cookie,
    local:localStorage.getItem('stone'), indexed:get.result ?? null});
};
open.onerror=()=>report('error', {error:String(open.error)});
</script>""")
        self.send_error(404)


def load_worker(kind, root, stop):
    """One bounded nice-19 worker; disk syncing affects only its own one-MiB file."""
    import resource
    os.nice(19)
    if kind == "disk":
        subprocess.run(["ionice", "-c", "3", "-p", str(os.getpid())], check=True)
    start = time.monotonic()
    start_ns = time.monotonic_ns()
    end = start + 3
    operations = 0
    written = 0
    if kind == "cpu":
        while time.monotonic() < end and not stop.exists():
            value = 0
            for n in range(4096):
                value = (value * 31 + n) % 1000000007
            operations += 4096
            if operations == 4096:
                (root / "cpu.ready").touch()
    else:
        path = root / "load-file"
        with path.open("wb", buffering=0) as file:
            block = b"x" * (1 << 20)
            while time.monotonic() < end and not stop.exists():
                file.seek(0)
                file.write(block)
                os.fdatasync(file.fileno())
                operations += 1
                written += len(block)
                if operations == 1:
                    (root / "disk.ready").touch()
                time.sleep(0.05)
        path.unlink()
    used = resource.getrusage(resource.RUSAGE_SELF)
    print(json.dumps(dict(kind=kind, pid=os.getpid(), nice=os.getpriority(os.PRIO_PROCESS, 0),
                          start_ns=start_ns, end_ns=time.monotonic_ns(),
                          elapsed=time.monotonic()-start, operations=operations,
                          bytes=written, user=used.ru_utime, system=used.ru_stime,
                          block_output=used.ru_oublock)), flush=True)


def load_start(home):
    stop = home / "load.stop"
    workers = [subprocess.Popen([sys.executable, "-B", __file__, "--worker", kind,
                                str(home), str(stop)], text=True, stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE)
               for kind in ("cpu", "disk")]
    end = time.monotonic() + PATIENCE
    while not all((home / f"{kind}.ready").exists() for kind in ("cpu", "disk")):
        if time.monotonic() > end or any(worker.poll() is not None for worker in workers):
            stop.touch()
            raise AssertionError("load workers did not become ready")
        time.sleep(0.01)
    return stop, workers


def load_stop(stop, workers):
    stop.touch()
    metrics = []
    for worker in workers:
        out, error = worker.communicate(timeout=10)
        if worker.returncode:
            raise AssertionError(dict(pid=worker.pid, exit=worker.returncode, stderr=error))
        metric = json.loads(out)
        if metric["operations"] == 0:
            raise AssertionError(("load did no work", metric))
        metrics.append(metric)
    return metrics


def transition(app, kind, password):
    if kind == "quit":
        app.send("stop")
    elif kind == "lock":
        app.lock("school")
        app.send("stop")
    elif kind == "last-page-quit":
        app.send("all", commands=[dict(do="close pages"), dict(do="stop")])
    elif kind == "locking-quit":
        app.send("all", commands=[dict(do="lock", name="school"), dict(do="stop")])
    elif kind == "unlocking-quit":
        app.lock("school")
        app.send("all", commands=[dict(do="unlock", name="school", password=password),
                                 dict(do="stop")])
    else:
        raise ValueError(kind)
    app.wait("stopped")
    code = app.process.wait(PATIENCE)
    app.journal.event("process_end", pid=app.pid, exit=code)
    app.close()
    if code:
        raise AssertionError(("browser exit", code))


def observed_class(profiles):
    class Observed(profiles.Wakaba):
        def __init__(self, home, journal, **options):
            self.journal = journal
            super().__init__(home, **options)

        def read(self):
            for line in self.process.stdout:
                item = json.loads(line)
                self.journal.event("browser_event", pid=self.process.pid, detail=item)
                self.events.put(item)
            self.events.put(dict(event="end"))

        def send(self, do, **more):
            self.journal.event("command", pid=self.process.pid, do=do, **more)
            super().send(do, **more)
    return Observed


def one_case(root, number, spec, site, profiles, Observed, flush=False):
    value = f"fresh{number:04d}"
    home = root / "cases" / value
    home.mkdir(parents=True)
    journal = Journal(root / "logs/cases" / f"{value}.jsonl")
    site.journal = journal
    while not site.answers.empty():
        site.answers.get_nowait()
    journal.event("case_start", number=number, spec=spec, loadavg=os.getloadavg())
    apps = []
    load = None
    result = dict(number=number, value=value, flush=flush, **spec)
    try:
        app = Observed(home, journal).ready()
        apps.append(app)
        if app.create("school")["result"] != "Created":
            raise AssertionError("profile not created")
        app.send("open", name="school", url=site.address("prepare", value, spec["method"]))
        site.wait("ready")
        if spec["loaded"]:
            load = load_start(home)
        app.send("navigate", url=site.address("write", value, spec["method"]))
        seen = site.wait("seen")
        if seen["http_cookie"] != expected_cookie(spec["method"], value):
            raise AssertionError(("page never saw cookie", seen))
        if spec["method"] == "script" and seen["document_cookie"] != expected_cookie("script", value):
            raise AssertionError(("document never saw cookie", seen))
        remaining = seen["observed_ns"] / 1e9 + spec["delay_ms"] / 1000 - time.monotonic()
        if remaining > 0:
            time.sleep(remaining)
        if flush:
            app.send("flush cookies", name="school")
            accepted = app.wait("cookie flush asked")["accepted"]
            if not accepted:
                raise AssertionError("cookie flush refused")
            app.wait("cookie flush complete")
        asked = journal.event("transition_begin", kind=spec["transition"])
        result["actual_delay_ms"] = (asked["mono_ns"] - seen["observed_ns"]) / 1e6
        transition(app, spec["transition"], profiles.scrambled(profiles.PASSWORD))
        if load:
            result["load"] = load_stop(*load)
            load = None
        app = Observed(home, journal).ready()
        apps.append(app)
        app.unlock("school")
        app.send("open", name="school", url=site.address("read", value, spec["method"]))
        readback = site.wait("read")
        result["readback"] = readback
        result["ok"] = readback_matches(spec["method"], value, readback)
        transition(app, "quit", profiles.scrambled(profiles.PASSWORD))
        result["changes_lost"] = any(item.get("event") == "changes lost"
                                     for app in apps for item in app.seen)
    except Exception:
        result.update(ok=False, error=traceback.format_exc())
        journal.event("case_error", error=result["error"])
    finally:
        if load:
            try:
                result["load"] = load_stop(*load)
            except Exception:
                result["load_error"] = traceback.format_exc()
        for app in apps:
            if app.process.poll() is None:
                children = app.processes()
                app.process.kill()
                app.process.wait(PATIENCE)
                for pid in children:
                    if pid != app.pid:
                        try:
                            os.kill(pid, 9)
                        except ProcessLookupError:
                            pass
            app.process.stdout.close()
        if (home / "errors.txt").exists():
            shutil.copyfile(home / "errors.txt", root / "logs/cases" / f"{value}.stderr")
        journal.event("case_end", result=result)
        journal.close()
        if result.get("ok"):
            shutil.rmtree(home)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path)
    parser.add_argument("root", type=Path)
    parser.add_argument("--repeats", type=int, default=8)
    parser.add_argument("--delays", type=int, nargs="+", default=DELAYS)
    parser.add_argument("--flush", action="store_true",
                        help="diagnostic control only; not the baseline experiment")
    options = parser.parse_args()
    sys.argv = [__file__, str(options.probe.resolve())]
    import test_profiles as profiles
    root = options.root.resolve()
    (root / "logs/cases").mkdir(parents=True)
    observed = observed_class(profiles)
    site = Site()
    try:
        failures = 0
        with (root / "logs/results.jsonl").open("a", buffering=1) as output:
            for number, spec in enumerate(cases(options.repeats, options.delays), 1):
                result = one_case(root, number, spec, site, profiles, observed, options.flush)
                failures += not result["ok"]
                output.write(json.dumps(result) + "\n")
                print(json.dumps(dict(completed=number, ok=result["ok"], **spec)), flush=True)
    finally:
        site.shutdown()
        site.server_close()
    return 1 if failures else 0


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--worker":
        load_worker(sys.argv[2], Path(sys.argv[3]), Path(sys.argv[4]))
    else:
        sys.exit(main())
