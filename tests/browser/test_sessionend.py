#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Ends the session under the program, in every way that a desktop does it, and looks whether
the last cookie of a password profile was saved.

Usage: test_sessionend.py <endprobe>. Needs sway, which it starts without a screen.
"""

import http.server
import os
import queue
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

SKIPPED = 77
# For what waits for the disk. Not a limit of speed.
PATIENCE = 120

probe = None


class Site(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self):
        super().__init__(('127.0.0.1', 0), Handler)
        self.asked = queue.Queue()
        self.answer_written = threading.Event()
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def cookie_at(self, path):
        while True:
            asked, cookie = self.asked.get(timeout=PATIENCE)
            if asked == path:
                return cookie


class Handler(http.server.BaseHTTPRequestHandler):
    PAGES = {
        '/open': b"<script>fetch('/opened')</script>",
        '/write': b"<script>document.cookie = 'stone=lava; Max-Age=864000; Path=/';"
                  b"fetch('/written').then(() => { location.hash = 'on' })</script>",
    }

    def do_GET(self):
        page = self.PAGES.get(self.path, b'')
        if self.path == '/written':
            self.server.asked.put((self.path, ''))
            self.server.answer_written.wait(PATIENCE)
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(page)))
        self.end_headers()
        self.wfile.write(page)
        if self.path != '/written':
            self.server.asked.put((self.path, self.headers.get('Cookie', '')))

    def log_message(self, *arguments):
        pass


def with_children(pid):
    listed = subprocess.run(['ps', '-eo', 'pid=,ppid='], capture_output=True, text=True, check=True)
    parents = [tuple(map(int, line.split())) for line in listed.stdout.splitlines()]
    found = {pid}
    while more := {child for child, parent in parents if parent in found} - found:
        found |= more
    return found


def tell_to_end(pids):
    for pid in pids:
        try:
            os.kill(pid, signal.SIGTERM)
        except ProcessLookupError:
            pass


class TestSessionEnd(unittest.TestCase):
    def setUp(self):
        # Short: names of sockets go in it.
        folder = tempfile.TemporaryDirectory(prefix='end-')
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.site = Site()
        self.addCleanup(self.site.server_close)
        self.addCleanup(self.site.shutdown)
        self.environment = {name: value for name, value in os.environ.items()
                            if name not in ('DISPLAY', 'WAYLAND_DISPLAY', 'SWAYSOCK')}

    def start(self, path, **environment):
        url = f'http://school.localhost:{self.site.server_port}{path}'
        process = subprocess.Popen([probe, str(self.folder / 'profiles'), url], text=True,
                                   stdout=subprocess.PIPE,
                                   env=dict(self.environment, **environment))
        said = queue.Queue()
        reader = threading.Thread(target=lambda: [said.put(line.strip()) for line in process.stdout])
        reader.start()
        self.addCleanup(process.stdout.close)
        self.addCleanup(reader.join)
        self.addCleanup(process.wait)
        self.addCleanup(process.kill)
        process.said = said
        process.reader = reader
        return process

    def start_desktop(self, xwayland):
        runtime = self.folder / 'run'
        runtime.mkdir(mode=0o700)
        ready = self.folder / 'desktop'
        config = self.folder / 'sway.conf'
        config.write_text(f'xwayland {"force" if xwayland else "disable"}\n'
                          f'exec echo "$WAYLAND_DISPLAY $DISPLAY" > {ready}.new'
                          f' && mv {ready}.new {ready}\n')
        self.environment.update(XDG_RUNTIME_DIR=str(runtime))
        desktop = subprocess.Popen(
            ['sway', '-c', str(config)], stderr=subprocess.DEVNULL,
            env=dict(self.environment, WLR_BACKENDS='headless', WLR_RENDERER='pixman',
                     WLR_LIBINPUT_NO_DEVICES='1'))
        self.addCleanup(desktop.wait)
        self.addCleanup(desktop.kill)
        end = time.monotonic() + 30
        while not ready.exists():
            self.assertLess(time.monotonic(), end, 'sway did not start')
            time.sleep(0.05)
        names = ready.read_text().split()
        shown = dict(QT_QPA_PLATFORM='wayland', WAYLAND_DISPLAY=names[0])
        if xwayland:
            shown['DISPLAY'] = names[1]
        return desktop, shown

    def open_page(self, xwayland=True):
        """A page that has just set a cookie, on a desktop of its own."""
        # A new profile writes much more at its end. This one should be an old one.
        first = self.start('/open', QT_QPA_PLATFORM='offscreen')
        self.site.cookie_at('/opened')
        first.send_signal(signal.SIGTERM)
        self.assertEqual(first.wait(PATIENCE), 0)
        desktop, shown = self.start_desktop(xwayland)
        program = self.start('/write', **shown)
        self.site.cookie_at('/written')
        processes = with_children(program.pid)
        self.assertGreater(len(processes), 3)
        return desktop, program, processes

    @staticmethod
    def all_said(program):
        program.reader.join()
        return [program.said.get() for _ in range(program.said.qsize())]

    def check_cookie(self, processes):
        end = time.monotonic() + 30
        while any(Path(f'/proc/{pid}').exists() for pid in processes):
            self.assertLess(time.monotonic(), end, 'a process of the engine stays')
            time.sleep(0.05)
        self.start('/read', QT_QPA_PLATFORM='offscreen')
        self.assertEqual(self.site.cookie_at('/read'), 'stone=lava')

    def check_end(self, program, processes):
        self.assertEqual(program.wait(PATIENCE), 0)
        self.assertEqual(self.all_said(program)[-1:], ['ended'])
        self.check_cookie(processes)

    def test_told_to_end(self):
        _, program, processes = self.open_page()
        tell_to_end([program.pid])
        self.check_end(program, processes)

    def test_told_twice(self):
        _, program, processes = self.open_page()
        tell_to_end([program.pid])
        time.sleep(0.05)
        tell_to_end([program.pid])
        self.check_end(program, processes)

    # As systemd does it.
    def test_all_processes_told_to_end(self):
        _, program, processes = self.open_page()
        tell_to_end(processes)
        self.check_end(program, processes)

    # As niri does it: it just goes, and Qt and Alloy end the program at once. Nothing can be
    # saved then any more, so it has to be saved already.
    def check_desktop_goes(self, xwayland):
        desktop, program, processes = self.open_page(xwayland)
        # What was saved before the cookie was there doesn't count. Afterwards the page moves.
        while not program.said.empty():
            program.said.get()
        self.site.answer_written.set()
        self.assertEqual(program.said.get(timeout=PATIENCE), 'saved')
        desktop.terminate()
        program.wait(PATIENCE)
        self.assertNotIn('ended', self.all_said(program))
        self.check_cookie(processes)

    def test_desktop_goes(self):
        self.check_desktop_goes(True)

    def test_desktop_without_xwayland_goes(self):
        self.check_desktop_goes(False)


if __name__ == '__main__':
    if not shutil.which('sway'):
        print('Skipped: needs sway')
        sys.exit(SKIPPED)
    probe = sys.argv.pop(1)
    unittest.main()
