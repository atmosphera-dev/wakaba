#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""What is left of a window when it is closed: test_contexts.py <windowprobe> [test...]

Nothing may be: its context ends, and the next window knows nothing of it. Runs in a
network of its own; see ownnetwork.py. Where that can't be made, it is skipped.

Set WAKABA_REPORT to a file to get the memory that was used before and after.
"""

import collections
import http.server
import json
import os
import sys
import tempfile
import threading
import time
import unittest
import urllib.parse
from pathlib import Path

from ownnetwork import PATIENCE, SITES, Names, Wakaba, enter_network

WINDOWS = 20
MODES = ('no profile', 'guest')
# In one window. No profile is always there, too.
CONTEXTS = {'no profile': 1, 'guest': 2}

# Says what it finds from before, and leaves something.
PAGE = b'''<!doctype html><meta charset="utf-8"><title>Volcano</title>
<script>
function show() {
    const cookie = document.cookie;
    document.cookie = 'visited=yes';
    let stored = '';
    try {
        stored = localStorage.getItem('stone') ?? '';
        localStorage.setItem('stone', 'basalt');
    } catch {}
    fetch(`/say?${new URL(location).searchParams.get('n')} [${cookie}] [${stored}]`);
}
if (location.pathname === '/working')
    new SharedWorker('/worker.js');
</script>
<img src="/picture.png" alt="" onload="show()" onerror="show()">'''
WORKER = b"setInterval(() => fetch('/tick'), 100)"
PICTURE = b'<svg xmlns="http://www.w3.org/2000/svg" width="20" height="20"/>'

Request = collections.namedtuple('Request', 'connection path cookie')


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self):
        super().__init__((SITES, 80), Handler)
        self.requests = []
        # The browser keeps them open for later. By number, those that it has ended.
        self.connections = 0
        self.ended = set()
        threading.Thread(target=self.serve_forever, daemon=True).start()


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def setup(self):
        super().setup()
        self.server.connections += 1
        self.number = self.server.connections

    def finish(self):
        super().finish()
        self.server.ended.add(self.number)

    def do_GET(self):
        path = urllib.parse.unquote(self.path)
        self.server.requests.append(Request(self.number, path, self.headers.get('Cookie')))
        kind, body, headers = {
            '/': ('text/html', PAGE, {}),
            '/page': ('text/html', PAGE, {}),
            '/working': ('text/html', PAGE, {}),
            '/worker.js': ('text/javascript', WORKER, {}),
            '/picture.png': ('image/svg+xml', PICTURE, {'Cache-Control': 'max-age=3600'}),
        }.get(path.split('?')[0], ('text/plain', b'', {}))
        self.send_response(200)
        for name, value in ({'Content-Type': kind, 'Content-Length': len(body)} | headers).items():
            self.send_header(name, str(value))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def helpers(program):
    """The processes that show pages, by their number."""
    found = []
    for entry in Path('/proc').iterdir():
        try:
            if (entry.name.isdigit() and b'--type=renderer' in (entry / 'cmdline').read_bytes()
                    and os.readlink(entry / 'exe') == str(program)):
                found.append(int(entry.name))
        except OSError:
            pass
    return found


def memory(pid):
    """What a process has for itself, in MB."""
    for line in Path(f'/proc/{pid}/smaps_rollup').read_text().splitlines():
        if line.startswith('Pss:'):
            return int(line.split()[1]) // 1024
    return 0


class ContextsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.names = Names()
        cls.server = Server()

    def setUp(self):
        folder = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        self.addCleanup(folder.cleanup)
        self.wakaba = Wakaba(folder.name, PROBE)
        self.addCleanup(self.wakaba.end)
        self.server.requests.clear()
        self.pages = 0

    def wait_for(self, condition, what):
        end = time.monotonic() + PATIENCE
        while not (found := condition()):
            if time.monotonic() > end:
                self.fail(f'waited in vain for {what}')
            time.sleep(0.02)
        return found

    def visit(self, do, window=0, page='page', **more):
        """Go to the page, in a new window or on from the last page. Returns what it found
        from before, and what was asked for."""
        self.pages += 1
        before = len(self.server.requests)
        address = f'http://www.example.com/{page}?n={self.pages}'
        self.wakaba.send(do, window=window, url=address, **more)
        said = self.wait_for(
            lambda: next((one.path for one in list(self.server.requests)
                          if one.path.startswith(f'/say?{self.pages} ')), None), address)
        return said.split(' ', 1)[1], self.server.requests[before:]

    def close(self, window=0):
        left = self.wakaba.ask('left')
        self.wakaba.send('close', window=window)
        self.wait_for(lambda: self.wakaba.ask('left')['windows'] < left['windows'], 'the window')

    def assert_nothing_left(self):
        """Neither for us, nor for Alloy, nor on the network."""
        self.wait_for(lambda: self.left() == (0, 0), 'the contexts to end')
        self.wait_for(lambda: not helpers(PROBE), 'the processes to end')
        self.wait_for(lambda: len(self.server.ended) == self.server.connections,
                      'the connections to end')
        # Where Alloy keeps what is saved until the user has said where to. The lock says
        # that Wakaba runs.
        kept = [path.name for path in (self.wakaba.home / 'tmp').rglob('*') if path.is_file()]
        self.assertEqual(kept, ['lock'])

    def left(self):
        left = self.wakaba.ask('left')
        return left['contexts'], left['used']

    def test_typed_names_of_a_site_without_https(self):
        """Nobody listens on port 443 of it, and http answers. Names mostly come without a path."""
        def shows(title, own_page):
            def state():
                now = self.wakaba.ask('status')
                is_there = now['title'] == title and now['ownPage'] == own_page
                return now if is_there and not now['loading'] else None
            return state

        self.wakaba.open('guest', 'http://www.example.com/page?n=0')
        for text, path in (('www.example.com', '/'), ('WWW.Example.com', '/'),
                           ('www.example.org/', '/'), ('www.example.com?a', '/?a'),
                           ('www.example.com/page?a', '/page?a'), ('M\u00fcnchen.example.org', '/')):
            with self.subTest(text):
                # So that no page of the same name is there already.
                self.wakaba.send('type', text='localhost/page?between')
                self.wait_for(shows('No answer', True), 'no answer')
                self.server.requests.clear()
                self.wakaba.send('type', text=text)
                status = self.wait_for(shows('Volcano', False), text)
                self.assertTrue(status['address'].startswith('http://'), status['address'])
                self.assertEqual(self.server.requests[0].path, path)

    def test_one_window_after_the_other(self):
        for mode in MODES:
            with self.subTest(mode):
                before = memory(self.wakaba.pid)
                used = []
                for _ in range(WINDOWS):
                    found, _ = self.visit('open', mode=mode)
                    self.assertEqual(found, '[] []')
                    self.assertEqual(self.left(), (CONTEXTS[mode], 0))
                    self.close()
                    self.assert_nothing_left()
                    used.append(memory(self.wakaba.pid))
                self.report(mode=mode, before=before, after=used)
        self.assertEqual(self.wakaba.stop(), 0)

    # What a window of this kind remembers itself shows that the test would notice it.
    def test_next_window_starts_fresh(self):
        for mode in MODES:
            with self.subTest(mode):
                keeps = mode == 'guest'
                found, first = self.visit('open', mode=mode)
                self.assertEqual(found, '[] []')
                found, second = self.visit('go on')
                self.assertEqual(found, '[visited=yes] [basalt]' if keeps else '[] []')
                self.assertEqual(self.knows(first, second), (keeps, keeps, keeps))
                self.close()
                self.assert_nothing_left()

                found, third = self.visit('open', mode=mode)
                self.assertEqual(found, '[] []')
                self.assertEqual(self.knows(first + second, third), (False, False, False))
                self.close()
                self.assert_nothing_left()
        self.assertEqual(self.wakaba.stop(), 0)

    @staticmethod
    def knows(earlier, later):
        """Whether the later requests make use of a cookie, a picture and a connection of the
        earlier ones."""
        return (any(one.cookie for one in later if one.path.startswith('/page')),
                not any(one.path == '/picture.png' for one in later),
                bool({one.connection for one in earlier} & {one.connection for one in later}))

    def test_other_windows_go_on(self):
        for window in (1, 2):
            self.assertEqual(self.visit('open', window, mode='guest')[0], '[] []')
        self.close(1)
        self.wait_for(lambda: self.left() == (CONTEXTS['guest'], 0), 'the first context to end')
        self.assertEqual(self.visit('go on', 2)[0], '[visited=yes] [basalt]')
        self.close(2)
        self.assert_nothing_left()
        self.assertEqual(self.wakaba.stop(), 0)

    def assert_no_site_files(self):
        """Memory-only state stays off disk even while the window is open."""
        for path in self.wakaba.home.rglob('*'):
            if path.is_file():
                content = path.read_bytes()
                for value in (b'www.example.com', b'visited=yes', b'basalt'):
                    self.assertNotIn(value, content, str(path))

    def test_guest_tabs_share_only_their_window(self):
        self.assertEqual(self.visit('open', mode='guest')[0], '[] []')
        self.assertEqual(self.visit('new tab')[0], '[visited=yes] [basalt]')
        self.assertEqual(self.left(), (CONTEXTS['guest'], 0))
        self.assert_no_site_files()
        self.assertEqual(self.visit('open', window=1, mode='guest')[0], '[] []')
        self.assertEqual(self.visit('go on', window=1)[0], '[visited=yes] [basalt]')
        self.assert_no_site_files()
        self.close()
        self.assertEqual(self.visit('go on', window=1)[0], '[visited=yes] [basalt]')
        self.close(1)
        self.assert_nothing_left()
        self.assert_no_site_files()
        self.assertEqual(self.wakaba.stop(), 0)

    # It belongs to no page, so it could go on without one.
    def test_worker_ends(self):
        self.visit('open', page='working', mode='guest')
        self.wait_for(self.ticks, 'the worker')
        self.close()
        self.assert_nothing_left()
        self.server.requests.clear()
        time.sleep(1)
        self.assertEqual(self.ticks(), 0)
        self.assertEqual(self.wakaba.stop(), 0)

    def ticks(self):
        return sum(one.path == '/tick' for one in list(self.server.requests))

    @staticmethod
    def report(**what):
        if path := os.environ.get('WAKABA_REPORT'):
            with open(path, 'a') as file:
                file.write(json.dumps(what) + '\n')


if __name__ == '__main__':
    if not os.environ.get('WAKABA_IN_NETWORK'):
        enter_network()
    PROBE = Path(sys.argv.pop(1)).absolute()
    unittest.main()
