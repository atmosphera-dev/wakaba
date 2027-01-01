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
import signal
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
fetch('/loaded' + location.pathname);
</script>'''
STUCK_PAGE = b'''<!doctype html><meta charset="utf-8">
<script>
fetch('/loaded' + location.pathname).then(() => { for (;;); });
</script>'''

program = None


class Pages(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self):
        super().__init__(('127.0.0.1', 0), Handler)
        # Only the page that is waited for sets it. An earlier one can say so late, when its
        # Wakaba is gone already.
        self.loaded = threading.Event()
        self.awaited = None
        # The pages that were asked for, in this order.
        self.asked = []
        # Those that said they are there, and whether they had their cookie then.
        self.cookies = {}
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def expect(self, path):
        """From now on wait for the page with this path."""
        self.awaited = path
        self.loaded.clear()


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path.startswith('/loaded/'):
            self.server.cookies[self.path.removeprefix('/loaded')] = 'Cookie' in self.headers
            if self.path == f'/loaded{self.server.awaited}':
                self.server.loaded.set()
        elif self.path != '/favicon.ico':
            self.server.asked.append(self.path)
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


def with_own_runtime_folder(environment, folder):
    """The same desktop, but no other Wakaba is found there.

    There is one Wakaba for each session, and a second one hands its address to it.
    """
    folder = Path(folder)
    folder.mkdir(mode=0o700, exist_ok=True)
    changed = environment | {'XDG_RUNTIME_DIR': str(folder)}
    if usual := os.environ.get('XDG_RUNTIME_DIR'):
        # Both are found through it unless they are named with their path.
        changed |= {
            'WAYLAND_DISPLAY': str(Path(usual) / os.environ.get('WAYLAND_DISPLAY', 'wayland-0')),
            'DBUS_SESSION_BUS_ADDRESS': os.environ.get(
                'DBUS_SESSION_BUS_ADDRESS', f'unix:path={usual}/bus'
            ),
        }
    return changed


class Run:
    """The program with a home directory and a session of its own.

    In the same directory it is another start in the same session.
    """

    def __init__(self, directory, address=None, changes=None, options=()):
        self.home = Path(directory) / 'home'
        self.temporary = Path(directory) / 'tmp'
        self.home.mkdir(exist_ok=True)
        self.temporary.mkdir(exist_ok=True)
        environment = {
            name: value for name, value in os.environ.items() if not name.startswith('XDG_')
        }
        environment |= {
            'HOME': str(self.home),
            'TMPDIR': str(self.temporary),
        }
        environment = with_own_runtime_folder(environment, Path(directory) / 'run')
        environment |= changes or {}
        arguments = [program, *options, *([] if address is None else [address])]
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
        self.pages.expect(f'/{path}')
        run = self.start_again(name, path)
        self.assertTrue(self.pages.loaded.wait(30), 'the page did not load')
        wait_for(run.window, 'the window')
        return run

    def start_again(self, name, path=None, changes=None, options=()):
        """Another start in that session, perhaps the first one."""
        directory = Path(self.directory) / name
        directory.mkdir(exist_ok=True)
        address = None if path is None else f'http://127.0.0.1:{self.pages.server_port}/{path}'
        run = Run(directory, address, changes, options)
        self.addCleanup(run.process.wait)
        self.addCleanup(run.process.kill)
        return run

    def wait_for_pages(self, *paths):
        wait_for(lambda: len(self.pages.asked) >= len(paths), f'{len(paths)} pages', 60)
        self.assertEqual(self.pages.asked, [f'/{path}' for path in paths])

    def test_second_start_hands_over(self):
        run = self.start('one', 'first')
        second = self.start_again('one', 'second?a=1&b=%20')
        self.assertEqual(second.process.wait(timeout=20), 0)
        self.wait_for_pages('first', 'second?a=1&b=%20')
        self.assertIsNone(run.process.poll())
        self.assertEqual(second.windows(), [])

    def test_second_start_without_address(self):
        run = self.start('one')
        self.assertEqual(self.start_again('one').process.wait(timeout=20), 0)
        wait_for(lambda: len(run.windows()) == 2, 'another window')

    def test_starts_at_the_same_moment(self):
        runs = [self.start_again('one', str(number)) for number in range(4)]
        wait_for(lambda: len(self.pages.asked) == 4, 'all pages', 60)
        self.assertEqual(sorted(self.pages.asked), ['/0', '/1', '/2', '/3'])
        wait_for(lambda: sum(run.process.poll() is None for run in runs) == 1, 'one program')
        self.assertEqual([run.process.poll() for run in runs].count(0), 3)

    def test_start_while_ending(self):
        for number in range(ROUNDS):
            with self.subTest(round=number):
                self.pages.asked.clear()
                name = f'ending{number}'
                run = self.start(name, 'first')
                run.process.terminate()
                time.sleep(number * 0.02)
                second = self.start_again(name, 'second')
                self.assertEqual(run.process.wait(timeout=30), 0)
                self.wait_for_pages('first', 'second')
                wait_for(second.window, 'the window')
                second.process.kill()

    def test_start_after_a_crash(self):
        run = self.start('one', 'first')
        run.process.kill()
        run.process.wait(timeout=30)
        self.start_again('one', 'second')
        self.wait_for_pages('first', 'second')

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
        for number, argument in enumerate(('--no-sandbox', 'chrome://version', '/etc/hostname')):
            with self.subTest(argument=argument):
                directory = Path(self.directory) / f'wrong{number}'
                directory.mkdir()
                run = Run(directory, argument)
                self.addCleanup(run.process.wait)
                self.addCleanup(run.process.kill)
                # The page that says so, and nothing else.
                wait_for(run.window, 'the window')
                time.sleep(2)
                self.assertIsNone(run.process.poll())
                self.assertEqual(run.close(), 0)

    def dismiss(self, run):
        """Close the small window of a start that shows nothing else."""
        wait_for(run.window, 'the window that says what is wrong', 60)
        self.assertEqual(len(run.windows()), 1)
        self.assertIsNone(run.process.poll())
        return run.close()

    def test_cannot_start(self):
        for path in ('1', '2'):
            run = self.start_again('one', path, {'TMPDIR': '/nowhere'})
            self.assertEqual(self.dismiss(run), 1)
        self.assertEqual(self.pages.asked, [])

    def test_places(self):
        def start(*options):
            """In the same session, with these options before the address."""
            self.pages.asked.clear()
            page = f'http://127.0.0.1:{self.pages.server_port}/{len(options)}'
            return self.start_again('one', options=[*options, page])

        # The first one starts Wakaba, the others hand over.
        run = start('--place', 'guest')
        wait_for(run.window, 'the window')
        wait_for(lambda: self.pages.asked == ['/2'], 'the page')
        self.assertEqual(start('--place', 'none').process.wait(timeout=30), 0)
        wait_for(lambda: self.pages.asked == ['/2'], 'the page')
        self.assertEqual(len(run.windows()), 1)
        two = start('--place', 'none', '--new-window')
        self.assertEqual(two.process.wait(timeout=30), 0)
        wait_for(lambda: len(run.windows()) == 2, 'another window')
        wait_for(lambda: self.pages.asked == ['/3'], 'the page')
        gone = '6a1f0f58-7a3b-4c55-9e0c-1d2f3a4b5c6d'
        for unknown in gone, 'x' * 65:
            self.assertEqual(self.dismiss(start('--place', unknown)), 4)
            self.assertEqual(self.pages.asked, [])
        self.assertEqual(len(run.windows()), 2)
        run.process.terminate()
        run.process.wait(timeout=30)
        # Nobody runs any more, and that one doesn't start the engine for nothing.
        self.assertEqual(self.dismiss(start('--place', gone)), 4)
        self.assertEqual(self.pages.asked, [])

    def test_the_start_leaves_no_traces(self):
        """Neither in the arguments, which every user can read, nor in the environment."""
        secrets = {'address': 'an-address-7351', 'long': 'l' * 60000, 'token': 'a-token-7351',
                   'place': 'guest'}
        environment = {'XDG_ACTIVATION_TOKEN': secrets['token'],
                       'DESKTOP_STARTUP_ID': secrets['token']}

        def traces():
            found = []
            for pid in processes():
                for kind in ('cmdline', 'environ'):
                    try:
                        content = Path(f'/proc/{pid}/{kind}').read_bytes().decode()
                    except OSError:
                        continue
                    found += [f'{name} in {kind} of {pid}' for name, secret in secrets.items()
                              if secret in content]
            return found

        for name in ('address', 'long'):
            with self.subTest(name):
                self.pages.asked.clear()
                run = self.start_again(name, secrets[name], environment, ['--place', 'guest'])
                self.wait_for_pages(secrets[name])
                wait_for(run.window, 'the window')
                self.assertGreater(len(processes()), 3)
                self.assertEqual(traces(), [])
                arguments = Path(f'/proc/{run.process.pid}/cmdline').read_bytes()
                self.assertEqual(arguments.rstrip(b'\0').decode(), program)
                # One that waits for the other can do so for long.
                run.process.send_signal(signal.SIGSTOP)
                second = self.start_again(name, secrets[name], environment, ['--place', 'guest'])
                wait_for(second.window, 'the window that says what is wrong', 60)
                self.assertEqual(traces(), [])
                run.process.kill()
                second.process.kill()
                wait_for(lambda: not processes(), 'the processes to end')

    def test_silent_program(self):
        run = self.start('one', 'first')
        run.process.send_signal(signal.SIGSTOP)
        given_up = self.start_again('one', 'given-up')
        self.assertEqual(self.dismiss(given_up), 3)
        waiting = self.start_again('one', 'waiting')
        wait_for(waiting.window, 'the window that says what is wrong', 60)
        run.process.send_signal(signal.SIGCONT)
        self.assertEqual(waiting.process.wait(timeout=30), 0)
        wait_for(lambda: '/waiting' in self.pages.asked, 'the page')
        self.assertNotIn('/given-up', self.pages.asked)

    def test_leftovers_of_the_starting_program(self):
        for name, value in (
            ('DISPLAY', ':7777'),
            ('QT_WAYLAND_SHELL_INTEGRATION', 'layer-shell'),
        ):
            with self.subTest(variable=name):
                self.pages.asked.clear()
                run = self.start_again(name, name, {name: value})
                wait_for(run.window, 'the window')
                self.wait_for_pages(name)

    def test_many_links_quickly(self):
        run = self.start('one', 'first')
        paths = [str(number) for number in range(20)]
        starts = []
        for path in paths:
            starts.append(self.start_again('one', path))
            # As fast as somebody can click.
            time.sleep(0.15)
        for start in starts:
            self.assertEqual(start.process.wait(timeout=60), 0)
        wait_for(lambda: len(self.pages.asked) == 21, 'all pages', 60)
        # The pages load side by side; tst_windows looks at the order of the tabs.
        self.assertEqual(sorted(self.pages.asked), sorted(['/first', *(f'/{p}' for p in paths)]))
        self.assertEqual(len(run.windows()), 1)


if __name__ == '__main__':
    if not os.environ.get('NIRI_SOCKET'):
        print('This test needs a niri desktop.')
        sys.exit(SKIPPED)
    program = os.path.abspath(sys.argv.pop(1))
    unittest.main()
