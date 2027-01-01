#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Asks the real program over a session bus of its own, while it runs and while it doesn't.

Usage: test_bus.py <wakaba>. Needs a niri desktop, dbus-daemon and busctl; elsewhere it is
skipped.
"""

import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path

import test_program
from test_program import Pages, niri, processes, wait_for, with_own_runtime_folder

NAME = 'app.atmosphera.Wakaba'
VOLCANO = '6a1f0f58-7a3b-4c55-9e0c-1d2f3a4b5c6d'
GONE = '7b2f0f58-7a3b-4c55-9e0c-1d2f3a4b5c6d'


def main_processes():
    """Return the processes of the program without the helpers of the engine."""
    found = {}
    for pid in processes():
        try:
            command = Path(f'/proc/{pid}/cmdline').read_bytes().replace(b'\0', b' ').decode()
        except OSError:
            continue
        if '--type=' not in command:
            found[pid] = command
    return found


class TestBus(unittest.TestCase):
    def setUp(self):
        folder = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, folder, ignore_errors=True)
        self.folder = Path(folder)
        home = self.folder / 'home'
        data = home / '.local/share/wakaba'
        (data / 'profiles' / VOLCANO).mkdir(parents=True)
        (data / 'profiles.json').write_text(
            json.dumps({'version': 1, 'profiles': [{'id': VOLCANO, 'handle': 'Volcano'}]}),
            encoding='utf-8',
        )
        temporary = self.folder / 'tmp'
        temporary.mkdir()
        services = self.folder / 'share/dbus-1/services'
        services.mkdir(parents=True)
        (services / f'{NAME}.service').write_text(
            f'[D-BUS Service]\nName={NAME}\nExec={test_program.program} --dbus-service\n',
            encoding='utf-8',
        )
        environment = {
            name: value for name, value in os.environ.items() if not name.startswith('XDG_')
        }
        environment |= {'HOME': str(home), 'TMPDIR': str(temporary)}
        environment = with_own_runtime_folder(environment, self.folder / 'run')
        environment |= {'XDG_DATA_DIRS': f'{self.folder / "share"}:/usr/local/share:/usr/share'}
        self.pages = Pages()
        self.addCleanup(self.pages.server_close)
        self.addCleanup(self.pages.shutdown)
        self.start_bus(environment)

    def start_bus(self, environment):
        """A bus that starts programs with this environment."""
        self.bus = subprocess.Popen(
            ['dbus-daemon', '--session', '--nofork', '--print-address', '--nopidfile'],
            env=environment, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True,
        )
        self.addCleanup(self.bus.wait)
        self.addCleanup(self.bus.kill)
        self.addCleanup(self.end_all)
        self.address = self.bus.stdout.readline().strip()
        self.addCleanup(self.bus.stdout.close)
        self.environment = environment | {'DBUS_SESSION_BUS_ADDRESS': self.address}

    def end_all(self):
        for pid in main_processes():
            os.kill(pid, signal.SIGKILL)
        wait_for(lambda: not processes(), 'the processes to end')

    def busctl(self, *arguments):
        return subprocess.run(
            ['busctl', f'--address={self.address}', '--json=short', '--timeout=60', *arguments],
            capture_output=True, text=True, timeout=90,
        )

    def call(self, method, *arguments):
        return self.busctl('call', NAME, '/app/atmosphera/Wakaba', f'{NAME}1', method, *arguments)

    def places(self):
        result = self.call('ListPlaces')
        self.assertEqual(result.returncode, 0, result.stderr)
        return json.loads(result.stdout)['data'][0]

    def page(self, name):
        return f'http://127.0.0.1:{self.pages.server_port}/{name}'

    def start_open(self, place, name):
        """Ask for a page, without waiting for the answer."""
        process = subprocess.Popen(
            ['busctl', f'--address={self.address}', '--timeout=60', 'call', NAME,
             '/app/atmosphera/Wakaba', f'{NAME}1', 'Open', 'ssa{sv}', place, self.page(name), '0'],
            stdout=subprocess.DEVNULL,
        )
        self.addCleanup(process.wait)
        return process

    def owner(self):
        result = self.busctl('call', 'org.freedesktop.DBus', '/org/freedesktop/DBus',
                             'org.freedesktop.DBus', 'GetConnectionUnixProcessID', 's', NAME)
        return json.loads(result.stdout)['data'][0] if result.returncode == 0 else None

    def windows(self):
        return [window for window in niri('windows') if window['pid'] in main_processes()]

    def test_asking_starts_no_browser(self):
        self.assertEqual(
            self.places(),
            [['none', 'none', 'No profile'], ['guest', 'guest', 'Guest'],
             [VOLCANO, 'profile', 'Volcano']],
        )
        self.assertEqual(self.call('Picture', 'si', VOLCANO, '64').returncode, 0)
        unknown = self.call('Open', 'ssa{sv}', GONE, self.page('gone'), '0')
        self.assertNotEqual(unknown.returncode, 0)
        self.assertIn('no such place', unknown.stderr)
        # Only the one that answers, without any helper of the engine.
        self.assertEqual(len(processes()), 1)
        self.assertEqual(self.windows(), [])
        self.assertFalse((self.folder / 'run/wakaba/running').exists())
        wait_for(lambda: not processes(), 'it to end by itself', 60)
        self.assertEqual(self.pages.asked, [])
        self.assertEqual(len(self.places()), 3)

    def test_opening_starts_it(self):
        self.assertEqual(self.start_open('guest', 'first').wait(timeout=60), 0)
        wait_for(lambda: self.pages.asked == ['/first'], 'the page', 60)
        # It has the name now, and the one that answered before is gone.
        wait_for(lambda: len(main_processes()) == 1, 'one program')
        pid = next(iter(main_processes()))
        wait_for(lambda: self.owner() == pid, 'the name')
        self.assertEqual(len(self.places()), 3)
        self.assertEqual(self.start_open('none', 'second').wait(timeout=60), 0)
        wait_for(lambda: self.pages.asked == ['/first', '/second'], 'the page')
        self.assertEqual(len(self.windows()), 1)
        # A locked profile keeps it.
        self.assertEqual(self.start_open(VOLCANO, 'locked').wait(timeout=60), 0)
        unknown = self.call('Open', 'ssa{sv}', GONE, self.page('gone'), '0')
        self.assertIn('no such place', unknown.stderr)
        self.assertEqual(self.pages.asked, ['/first', '/second'])
        self.assertEqual(list(main_processes()), [pid])

    def test_quick_calls(self):
        for running in (False, True):
            with self.subTest(running=running):
                self.pages.asked.clear()
                self.pages.cookies.clear()
                calls = [
                    self.start_open(('none', 'guest')[number % 2], str(number))
                    for number in range(10)
                ]
                self.assertEqual([call.wait(timeout=90) for call in calls], [0] * 10)
                wait_for(lambda: len(self.pages.asked) == 10, 'all pages', 60)
                self.assertEqual(sorted(self.pages.asked), [f'/{number}' for number in range(10)])
                # Each in its place: only Guest lets a page have a cookie.
                wait_for(lambda: len(self.pages.cookies) == 10, 'all pages to be there', 60)
                self.assertEqual(
                    self.pages.cookies, {f'/{number}': number % 2 == 1 for number in range(10)}
                )
                wait_for(lambda: len(main_processes()) == 1, 'one program')
                self.assertEqual(len(self.windows()), 1)

    def test_a_bus_that_knows_no_screen(self):
        without = {
            name: value for name, value in self.environment.items()
            if name not in ('DISPLAY', 'WAYLAND_DISPLAY')
        }
        self.start_bus(without)
        self.assertEqual(len(self.places()), 3)
        refused = self.call('Open', 'ssa{sv}', 'guest', self.page('unseen'), '0')
        self.assertNotEqual(refused.returncode, 0)
        self.assertIn("can't be started", refused.stderr)
        # Only the one that answers. Whoever asked can start Wakaba now.
        self.assertEqual(list(main_processes()), [self.owner()])
        self.assertEqual(self.pages.asked, [])

    def test_the_address_is_on_no_command_line(self):
        """Not even for a moment, and neither is the id of the profile."""
        secret = 'an-address-7351'
        seen = set()
        stop = threading.Event()

        def look():
            while not stop.is_set():
                for entry in Path('/proc').iterdir():
                    if not entry.name.isdigit():
                        continue
                    try:
                        command = (entry / 'cmdline').read_bytes()
                        # Whoever asks has them there. That is no program of ours.
                        if not command.startswith(test_program.program.encode()):
                            continue
                        seen.add('looked')
                        for kind in ('cmdline', 'environ'):
                            content = (entry / kind).read_bytes().decode(errors='replace')
                            seen.update(
                                f'{text} in {kind}' for text in (secret, VOLCANO, 'a-token')
                                if text in content
                            )
                    except OSError:
                        pass

        looking = threading.Thread(target=look)
        looking.start()
        try:
            for place in (VOLCANO, 'guest'):
                result = self.call('Open', 'ssa{sv}', place, self.page(secret), '1',
                                   'activation-token', 's', 'a-token')
                self.assertEqual(result.returncode, 0, result.stderr)
            wait_for(lambda: self.pages.asked == [f'/{secret}'], 'the page', 60)
        finally:
            stop.set()
            looking.join()
        self.assertEqual(seen, {'looked'})

    def test_one_that_dies_while_starting(self):
        self.assertEqual(len(self.places()), 3)
        call = subprocess.Popen(
            ['busctl', f'--address={self.address}', '--timeout=60', 'call', NAME,
             '/app/atmosphera/Wakaba', f'{NAME}1', 'Open', 'ssa{sv}', 'guest', self.page('lost'),
             '0'],
            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True,
        )
        started = wait_for(
            lambda: [pid for pid, command in main_processes().items()
                     if '--dbus-service' not in command],
            'Wakaba',
        )
        os.kill(started[0], signal.SIGKILL)
        refused = call.communicate(timeout=60)[1]
        self.assertNotEqual(call.returncode, 0)
        self.assertIn("can't be started", refused)
        # And one whose engine doesn't start says so to the user, too.
        self.start_bus(self.environment | {'TMPDIR': '/nowhere'})
        refused = self.call('Open', 'ssa{sv}', 'guest', self.page('lost'), '0')
        self.assertIn("can't be started", refused.stderr)
        wait_for(lambda: len(self.windows()) == 1, 'the window that says what is wrong')
        self.assertEqual(self.pages.asked, [])

    def test_opening_while_it_ends(self):
        self.assertEqual(self.start_open('none', 'first').wait(timeout=60), 0)
        wait_for(lambda: self.pages.asked == ['/first'], 'the page', 60)
        wait_for(lambda: self.owner() in main_processes(), 'the name')
        first = self.owner()
        os.kill(first, signal.SIGTERM)
        self.assertEqual(self.start_open('guest', 'second').wait(timeout=60), 0)
        wait_for(lambda: self.pages.asked == ['/first', '/second'], 'the page', 60)
        wait_for(lambda: first not in main_processes(), 'the first one to end')
        self.assertEqual(len(main_processes()), 1)

    def test_an_ordinary_start_is_not_kept_out(self):
        self.assertEqual(len(self.places()), 3)
        answering = self.owner()
        wakaba = subprocess.Popen([test_program.program, self.page('plain')], env=self.environment)
        self.addCleanup(wakaba.wait)
        self.addCleanup(wakaba.kill)
        wait_for(lambda: self.pages.asked == ['/plain'], 'the page', 60)
        wait_for(lambda: self.owner() == wakaba.pid, 'the name')
        wait_for(lambda: answering not in processes(), 'the other one to end')
        # An address is in no file, wherever it came from.
        for path in self.folder.rglob('*'):
            if path.is_file() and not path.is_symlink():
                self.assertNotIn(b'/plain', path.read_bytes(), path)

    def test_without_a_bus(self):
        self.environment['DBUS_SESSION_BUS_ADDRESS'] = f'unix:path={self.folder}/nobody'
        wakaba = subprocess.Popen([test_program.program, self.page('alone')], env=self.environment)
        self.addCleanup(wakaba.wait)
        self.addCleanup(wakaba.kill)
        wait_for(lambda: self.pages.asked == ['/alone'], 'the page', 60)


if __name__ == '__main__':
    if not os.environ.get('NIRI_SOCKET') or not shutil.which('dbus-daemon') \
            or not shutil.which('busctl'):
        print('This test needs a niri desktop, dbus-daemon and busctl.')
        sys.exit(test_program.SKIPPED)
    test_program.program = os.path.abspath(sys.argv.pop(1))
    unittest.main()
