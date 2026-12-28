#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Starts and closes the real program and looks at what it leaves behind.

Usage: test_program.py <wakaba>. Runs on a niri desktop, because closing a
window from outside needs the compositor's help; elsewhere it is skipped.
"""

import http.server
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

from proofchecks import windows_owned_by

SKIPPED = 77
ROUNDS = 20
PAGE = b'''<!doctype html><meta charset="utf-8"><body style="background: #ffff00">
<script>
document.cookie = 'a=b';
try { localStorage.setItem('a', 'b') } catch {}
fetch('/loaded');
</script>'''
STUCK_PAGE = b'''<!doctype html><meta charset="utf-8">
<script>
fetch('/loaded').then(() => { for (;;); });
</script>'''

program = None


class Pages(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self):
        super().__init__(('127.0.0.1', 0), Handler)
        self.loaded = threading.Event()
        threading.Thread(target=self.serve_forever, daemon=True).start()


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/loaded':
            self.server.loaded.set()
        page = STUCK_PAGE if self.path == '/stuck' else PAGE
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(page)))
        self.end_headers()
        self.wfile.write(page)

    def log_message(self, *arguments):
        pass


def niri(*arguments):
    result = subprocess.run(['niri', 'msg', '--json', *arguments], check=True, capture_output=True)
    return json.loads(result.stdout) if result.stdout.strip() else None


def wait_for(condition, what, seconds=30):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if result := condition():
            return result
        time.sleep(0.05)
    raise AssertionError(f'waited in vain for {what}')


def processes():
    """Return every process of the program, with its helpers.

    Helpers write their own command line, with spaces between the arguments.
    """
    found = []
    for entry in Path('/proc').iterdir():
        try:
            if entry.name.isdigit():
                command = (entry / 'cmdline').read_bytes().replace(b'\0', b' ')
                if command.startswith(program.encode() + b' '):
                    found.append(int(entry.name))
        except OSError:
            pass
    return found


def listening_sockets(pids=None, proc=Path('/proc')):
    """Return TCP listeners whose socket descriptors belong to the tested program."""
    owned = set()
    for pid in processes() if pids is None else pids:
        try:
            for fd in (proc / str(pid) / 'fd').iterdir():
                try:
                    name = os.readlink(fd)
                except FileNotFoundError:
                    continue
                if name.startswith('socket:[') and name.endswith(']'):
                    owned.add(name[8:-1])
        except FileNotFoundError:
            continue
        except PermissionError as error:
            raise unittest.SkipTest(f'cannot inspect sockets of process {pid}: {error}') from error
    found = set()
    for table in ('tcp', 'tcp6'):
        for line in (proc / 'net' / table).read_text(encoding='ascii').splitlines()[1:]:
            fields = line.split()
            if fields[3] == '0A' and fields[9] in owned:
                found.add(fields[1])
    return found


def files(directory):
    return sorted(
        str(path.relative_to(directory)) for path in Path(directory).rglob('*') if not path.is_dir()
    )


class Run:
    """The program with a home directory of its own."""

    def __init__(self, directory, address=None):
        self.home = Path(directory) / 'home'
        self.temporary = Path(directory) / 'tmp'
        self.home.mkdir()
        self.temporary.mkdir()
        environment = {
            name: value for name, value in os.environ.items() if not name.startswith('XDG_')
        }
        environment |= {
            'HOME': str(self.home),
            'TMPDIR': str(self.temporary),
            'XDG_RUNTIME_DIR': os.environ['XDG_RUNTIME_DIR'],
        }
        arguments = [program] if address is None else [program, address]
        self.process = subprocess.Popen(arguments, env=environment, cwd=self.home)

    def window(self):
        return next(iter(self.windows()), None)

    def windows(self):
        return windows_owned_by(niri('windows'), self.process.pid)

    def close(self):
        niri('action', 'close-window', '--id', str(self.window()['id']))
        return self.process.wait(timeout=30)


class TestProgram(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.directory)
        self.pages = Pages()
        self.addCleanup(self.pages.server_close)
        self.addCleanup(self.pages.shutdown)

    def start(self, name, path=''):
        directory = Path(self.directory) / name
        directory.mkdir()
        self.pages.loaded.clear()
        run = Run(directory, f'127.0.0.1:{self.pages.server_port}/{path}')
        self.addCleanup(run.process.kill)
        self.assertTrue(self.pages.loaded.wait(30), 'the page did not load')
        wait_for(run.window, 'the window')
        return run

    def test_closing_ends_everything(self):
        for number in range(ROUNDS):
            with self.subTest(round=number):
                run = self.start(f'round{number}')
                try:
                    self.assertGreater(len(processes()), 3)
                    self.assertEqual(run.close(), 0)
                    wait_for(lambda: not processes(), 'the processes to end', 10)
                finally:
                    run.process.kill()

    def test_closing_a_stuck_page(self):
        run = self.start('stuck', 'stuck')
        time.sleep(1)
        self.assertEqual(run.close(), 0)
        wait_for(lambda: not processes(), 'the processes to end', 10)

    def test_nothing_is_left(self):
        program_files = files(Path(program).parent)
        run = self.start('traces')
        time.sleep(5)
        self.assertEqual(listening_sockets(), set())
        self.assertFalse((run.home / '.config').exists())
        self.assertEqual(run.close(), 0)

        left = [
            name
            for name in files(run.home)
            if not name.startswith(('.cache/fontconfig/', '.cache/dconf/'))
        ]
        self.assertEqual(left, [])
        self.assertEqual(files(run.temporary), [])
        self.assertEqual(files(Path(program).parent), program_files)

    def test_wrong_arguments(self):
        for argument in ('--no-sandbox', 'chrome://version', 'not an address'):
            with self.subTest(argument=argument):
                result = subprocess.run([program, argument], capture_output=True, timeout=30)
                self.assertEqual(result.returncode, 2)


if __name__ == '__main__':
    if not os.environ.get('NIRI_SOCKET'):
        print('This test needs a niri desktop.')
        sys.exit(SKIPPED)
    program = os.path.abspath(sys.argv.pop(1))
    unittest.main()
