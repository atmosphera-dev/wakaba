#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Held native reads: Alloy's own navigation admission and user cancellation."""
import http.server
import json
import os
from pathlib import Path
import socket
import struct
import sys
import tempfile
import threading
import time
import unittest

from proofchecks import at_rest
from ownnetwork import (ORDINARY, PATIENCE, PROFILE, SITES, TRACKERS,
                        Names, Wakaba, Wire, enter_network)

PAGE = b'''<!doctype html><title>Protected page</title><script>
const done = value => fetch('/say?' + value);
const script = document.createElement('script');
script.src = 'http://sb.scorecardresearch.com/beacon.js';
const picture = document.createElement('img');
picture.src = 'http://sb.scorecardresearch.com/pixel.gif';
const frame = document.createElement('iframe');
frame.src = 'http://sb.scorecardresearch.com/frame';
const pending = [script, picture, frame].map(item => new Promise(resolve => {
  item.onload = item.onerror = resolve; document.documentElement.append(item);
}));
pending.push(fetch('http://sb.scorecardresearch.com/fetch', {mode:'no-cors'}).catch(() => {}));
fetch('http://friendly.example.net/ordinary').then(() => {
  Promise.all(pending).then(() => done('complete'));
});
</script><body>Protected page
<button style="position:absolute;left:0;top:0;width:200px;height:40px"
onclick="const child=window.open('/popup');if(child&&child.opener===window)fetch('/say?opener-first')">
Open linked page</button>
<button style="position:absolute;left:0;top:50px;width:200px;height:40px"
onclick="const child=window.open();if(child&&child.opener===window){
fetch('/say?blank-opener-first');child.document.title='Written blank'}">
Open blank page</button></body>'''

POPUP = b'''<!doctype html><script>
fetch('/say?opener-child-'+Boolean(opener));
if(opener)opener.postMessage('linked','*');
</script><title>Linked page</title>'''


class Connections:
    """Keep kernel timestamps, not receiver-thread times, across the release."""
    def __init__(self):
        self.values = []
        self.done = threading.Event()
        self.error = None
        self.marker = None
        self.drained = threading.Event()
        self.socket = socket.socket(socket.AF_PACKET, socket.SOCK_DGRAM, socket.htons(3))
        self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 * 1024 * 1024)
        self.socket.setsockopt(socket.SOL_SOCKET, 35, 1)  # Linux SO_TIMESTAMPNS
        self.socket.settimeout(.1)
        self.thread = threading.Thread(target=self.read)
        self.thread.start()

    def read(self):
        try:
            while not self.done.is_set():
                try:
                    packet, ancillary, _, address = self.socket.recvmsg(65535, 128)
                except socket.timeout:
                    continue
                if address[2] != socket.PACKET_OUTGOING:
                    continue
                if not packet or packet[0] >> 4 not in (4, 6):
                    continue
                if self.marker and packet.endswith(self.marker):
                    self.drained.set()
                target = Wire.target(packet)
                if target and target[0] == 'tcp':
                    when = next(struct.unpack('qq', value[:16]) for level, kind, value in ancillary
                                if level == socket.SOL_SOCKET and kind == 35)
                    self.values.append((when[0] * 10**9 + when[1], target[1]))
        except BaseException as error:
            self.error = error

    def flush(self):
        self.marker = os.urandom(32)
        self.drained.clear()
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as marker:
            marker.sendto(self.marker, (SITES, 40001))
        assert self.drained.wait(PATIENCE), 'Capture did not drain through its marker'

    def close(self):
        self.done.set()
        self.thread.join(PATIENCE)
        assert not self.thread.is_alive()
        _, drops = struct.unpack('II', self.socket.getsockopt(263, 6, 12)[:8])
        self.socket.close()
        assert not self.error, self.error
        assert drops == 0, drops


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, address):
        self.requests = []
        super().__init__((address, 80), Handler)
        threading.Thread(target=self.serve_forever, daemon=True).start()


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.requests.append(self.path)
        body = (PAGE if self.path.startswith('/page') else
                POPUP if self.path.startswith('/popup') else b'ok')
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Access-Control-Allow-Origin', '*')
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def wait_for(condition):
    end = time.monotonic() + PATIENCE
    while not (value := condition()):
        if time.monotonic() >= end:
            raise AssertionError('The expected state did not arrive')
        time.sleep(.01)
    return value


class FiltersFirstTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.names = Names()
        cls.pages = Server(SITES)
        cls.trackers = Server(TRACKERS)
        cls.ordinary = Server(ORDINARY)

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.root = Path(self.folder.name)
        self.hold = self.root / 'hold'
        self.hold.mkdir()
        self.probe = None
        self.released_at = None
        self.capture = Connections()
        self.addCleanup(self.capture.close)
        self.addCleanup(self.cleanup_probe)
        for server in (self.pages, self.trackers, self.ordinary):
            server.requests.clear()

    def cleanup_probe(self):
        self.release()
        if self.probe:
            self.probe.end()

    def release(self):
        if self.released_at is not None:
            return self.released_at
        when = time.time_ns()
        (self.hold / 'release').touch()
        self.released_at = when
        self.receipt('release', when_ns=when, folder=str(self.hold))
        return when

    def receipt(self, event, **values):
        if report := os.environ.get('WAKABA_FILTERS_FIRST_REPORT'):
            with open(report, 'a') as output:
                output.write(json.dumps({'test': self.id(), 'event': event, **values}) + '\n')

    def start(self, mode='no profile', fail=False, address='http://www.example.com/page',
              early=False):
        environment = {'LD_PRELOAD': str(SHIM), 'WAKABA_TEST_FILTER_HOLD': str(self.hold)}
        if fail:
            environment['WAKABA_TEST_FILTER_FAIL'] = '1'
        self.probe = Wakaba(self.root, PROBE, environment, arguments=(address,) if early else ())
        if not early:
            self.probe.open(mode, address)
        try:
            wait_for(lambda: list(self.hold.glob('held.*')))
        except AssertionError as error:
            raise AssertionError({
                'mode': mode, 'status': self.probe.ask('status'),
                'readiness': self.probe.ask('readiness'),
                'notice': self.probe.ask('notice'), 'pages': self.pages.requests,
            }) from error
        return wait_for(lambda: (status if (status := self.probe.ask('status'))['exists'] else None))

    def assert_waiting(self, status, address='http://www.example.com/page'):
        self.capture.flush()
        self.receipt('waiting', status=status, connections=list(self.capture.values))
        self.assertFalse(status['blockingReady'])
        self.assertTrue(status['loading'])
        self.assertEqual(status['address'], address)
        self.assertEqual(status['title'], '')
        self.assertFalse(status['back'])
        # Alloy creates the actual user browser, then holds its navigation.
        # There is no application-owned initializer or extra tab.
        self.assertEqual(status['tabs'], 1)

    def complete(self):
        try:
            wait_for(lambda: any(path == '/say?complete' for path in self.pages.requests))
        except AssertionError as error:
            raise AssertionError({
                'pages': self.pages.requests, 'ordinary': self.ordinary.requests,
                'trackers': self.trackers.requests, 'status': self.probe.ask('status'),
                'readiness': self.probe.ask('readiness'),
                'source': self.probe.ask('source')['text'][:1000],
            }) from error

    def verify_mode(self, mode):
        since = time.time_ns()
        self.assert_waiting(self.start(mode))
        released = self.release()
        self.complete()
        wait_for(lambda: self.probe.ask('status')['title'] == 'Protected page')
        wait_for(lambda: 'Open linked page' in self.probe.ask('source')['text'])
        self.assertTrue(self.probe.ask('status')['blockingReady'])
        self.assertFalse(self.probe.ask('status')['back'])
        self.assertEqual(self.trackers.requests, [])
        self.capture.flush()
        self.receipt('protected', mode=mode, released_ns=released,
                     connections=list(self.capture.values),
                     pages=list(self.pages.requests), trackers=list(self.trackers.requests))
        self.assertEqual([ip for when, ip in self.capture.values
                          if since <= when < released
                          and ip in (SITES, TRACKERS, ORDINARY)], [])
        self.probe.send('when drawn', text="fetch('/say?drawn')")
        wait_for(lambda: '/say?drawn' in self.pages.requests)
        self.probe.send('click', x=80, y=20)
        try:
            wait_for(lambda: '/say?opener-first' in self.pages.requests
                     and '/say?opener-child-true' in self.pages.requests)
        except AssertionError as error:
            raise AssertionError({'pages': self.pages.requests,
                                  'status': self.probe.ask('status'),
                                  'source': self.probe.ask('source')['text'][:1000],
                                  }) from error
        self.assertEqual(self.probe.ask('status')['tabs'], 2)
        self.probe.send('close tab')
        wait_for(lambda: self.probe.ask('status')['tabs'] == 1)
        self.probe.send('click', x=80, y=70)
        wait_for(lambda: '/say?blank-opener-first' in self.pages.requests)
        wait_for(lambda: self.probe.ask('status')['title'] == 'Written blank')
        self.assertEqual(self.probe.ask('status')['tabs'], 2)
        self.assertEqual(self.probe.stop(), 0)

    def test_no_profile(self):
        self.verify_mode('no profile')

    def test_guest(self):
        self.verify_mode('guest')

    def test_password_profile(self):
        self.verify_mode('profile')

    def stored_files(self):
        found = {}
        for path in (self.root / PROFILE).rglob('*'):
            try:
                if path.is_file() and (stat := path.stat()).st_size:
                    found[path] = stat.st_size, stat.st_mtime_ns
            except FileNotFoundError:
                pass
        return found

    def test_damage_and_lock_profile_while_lists_load(self):
        self.assert_waiting(self.start(mode='profile'))
        # Alloy would write over the damage while it still sets the profile up.
        files = at_rest(self.stored_files, PATIENCE)
        self.assertTrue(files, 'The native profile has no stored files to damage')
        damaged = max(files, key=lambda path: files[path][0])
        content = bytearray(damaged.read_bytes())
        offset = len(content) // 2
        before = content[offset]
        content[offset] ^= 1
        damaged.write_bytes(content)
        self.assertEqual(damaged.read_bytes()[offset], before ^ 1)
        self.receipt('damaged_while_loading', file=str(damaged.relative_to(self.root)),
                     offset=offset, before=before, after=content[offset],
                     held=[path.name for path in self.hold.glob('held.*')])
        self.assertFalse((self.hold / 'release').exists())
        self.probe.send('lock profile')
        locking = self.probe.wait('locking')
        self.assertFalse(locking['context'])
        self.receipt('locking_while_held', state=locking,
                     release_exists=(self.hold / 'release').exists())
        self.capture.flush()
        self.assertEqual(self.capture.values, [])
        self.assertEqual(self.pages.requests, [])
        self.release()
        locked = self.probe.wait('locked')
        self.assertTrue(locked['ok'])
        self.receipt('lock_finished', state=locked, context=False)
        self.assertEqual(self.probe.stop(), 0)
        self.capture.flush()
        self.assertEqual(self.pages.requests, [])
        self.assertEqual(self.trackers.requests, [])
        self.assertEqual([ip for _, ip in self.capture.values
                          if ip in (SITES, TRACKERS, ORDINARY)], [])

    def test_replacement(self):
        self.verify_replacement('no profile')

    def test_replacement_guest(self):
        self.verify_replacement('guest')

    def test_replacement_profile(self):
        self.verify_replacement('profile')

    def verify_replacement(self, mode):
        self.assert_waiting(self.start(mode))
        self.probe.send('go on', url='http://www.example.com/page?replacement')
        self.assertEqual(self.probe.ask('status')['address'],
                         'http://www.example.com/page?replacement')
        self.release()
        self.complete()
        self.assertNotIn('/page', self.pages.requests)
        self.assertIn('/page?replacement', self.pages.requests)

    def test_https_fallback(self):
        secure = 'https://www.example.com/page'
        self.assert_waiting(self.start(address=secure), address=secure)
        self.probe.send('go on', url=secure, otherwise='http://www.example.com/page')
        self.assertFalse(self.probe.ask('status')['blockingReady'])
        self.capture.flush()
        self.assertEqual(self.capture.values, [])
        self.release()
        self.complete()
        self.assertEqual(self.probe.ask('status')['address'], 'http://www.example.com/page')
        self.assertEqual(self.trackers.requests, [])

    def test_network_capable_local_page(self):
        local = self.root / 'local.html'
        local.write_text("""<!doctype html><title>Local page</title><script>
            fetch('http://sb.scorecardresearch.com/fetch', {mode:'no-cors'}).catch(()=>{});
            fetch('http://www.example.com/local-complete');
            </script>""")
        address = local.as_uri()
        self.assert_waiting(self.start(address=address), address=address)
        self.assertEqual(self.pages.requests, [])
        self.assertEqual(self.trackers.requests, [])
        self.capture.flush()
        self.assertEqual(self.capture.values, [])
        self.release()
        wait_for(lambda: '/local-complete' in self.pages.requests)

    def test_command_line_start(self):
        self.assert_waiting(self.start(early=True))
        self.capture.flush()
        self.assertEqual(self.capture.values, [])
        self.release()
        self.complete()
        self.assertEqual(self.trackers.requests, [])

    def test_two_waiting_windows(self):
        self.assert_waiting(self.start())
        self.probe.send('open', window=1, mode='no profile',
                        url='http://www.example.com/page?second-window')
        other = wait_for(lambda: (state if (state := self.probe.ask('status', window=1))['exists']
                                 else None))
        self.assert_waiting(other, address='http://www.example.com/page?second-window')
        self.probe.send('close', window=0)
        wait_for(lambda: self.probe.ask('left')['windows'] == 1)
        self.assertEqual(self.pages.requests, [])
        self.release()
        self.complete()
        self.assertNotIn('/page', self.pages.requests)
        self.assertIn('/page?second-window', self.pages.requests)
        self.assertEqual(self.trackers.requests, [])

    def test_stop(self):
        self.verify_stop('no profile')

    def test_stop_before_context_initialization(self):
        environment = {'LD_PRELOAD': str(SHIM), 'WAKABA_TEST_FILTER_HOLD': str(self.hold)}
        self.probe = Wakaba(self.root, PROBE, environment)
        self.probe.send('open', mode='no profile', url='http://www.example.com/page', stop=True)
        wait_for(lambda: list(self.hold.glob('held.*')))
        self.assertFalse(self.probe.ask('status')['loading'])
        self.release()
        wait_for(lambda: self.probe.ask('status')['blockingReady'])
        self.assertEqual(self.pages.requests, [])
        self.probe.send('reload')
        self.complete()

    def test_stop_guest(self):
        self.verify_stop('guest')

    def test_stop_profile(self):
        self.verify_stop('profile')

    def verify_stop(self, mode):
        self.assert_waiting(self.start(mode))
        self.probe.send('stop page')
        self.assertFalse(self.probe.ask('status')['loading'])
        self.release()
        wait_for(lambda: self.probe.ask('status')['blockingReady'])
        self.assertEqual(self.pages.requests, [])
        self.probe.send('reload')
        self.complete()

    def test_close_while_waiting(self):
        self.verify_close('no profile')

    def test_close_guest_while_waiting(self):
        self.verify_close('guest')

    def test_close_profile_while_waiting(self):
        self.verify_close('profile')

    def verify_close(self, mode):
        self.assert_waiting(self.start(mode))
        self.probe.send('close')
        wait_for(lambda: self.probe.ask('left')['windows'] == 0)
        self.assertEqual(self.pages.requests, [])
        self.release()
        self.assertEqual(self.probe.stop(), 0)
        self.probe.end()
        self.probe = None

    def test_failed_loading_uses_notice(self):
        self.assert_waiting(self.start(fail=True))
        self.release()
        self.complete()
        self.assertIn("can't block ads and trackers", self.probe.ask('notice')['text'])
        self.assertNotEqual(self.trackers.requests, [])

    def test_close_one_waiting_tab(self):
        self.assert_waiting(self.start())
        self.probe.send('new tab', url='http://www.example.com/page?second-tab')
        status = self.probe.ask('status')
        self.assertEqual(status['tabs'], 2)
        self.assertTrue(status['loading'])
        self.assertFalse(status['blockingReady'])
        self.probe.send('close tab')
        self.assertEqual(self.probe.ask('status')['tabs'], 1)
        self.release()
        self.complete()
        self.assertNotIn('/page?second-tab', self.pages.requests)

    def verify_quit(self, mode):
        self.assert_waiting(self.start(mode=mode))
        self.probe.send('close')
        # An unlocked password profile outlives its windows until Quit.
        left = wait_for(lambda: (state if (state := self.probe.ask('left'))['windows'] == 0
                                and (mode == 'profile'
                                     or state['contexts'] == state['used'] == 0) else None))
        self.receipt('closed_while_held', state=left)
        self.assertFalse((self.hold / 'release').exists())
        self.assertEqual(self.pages.requests, [])
        self.probe.send('stop')
        self.release()
        self.assertEqual(self.probe.process.wait(), 0)
        self.capture.flush()
        self.assertEqual(self.pages.requests, [])
        self.assertEqual([ip for _, ip in self.capture.values
                          if ip in (SITES, TRACKERS, ORDINARY)], [])

    def test_quit_while_reads_are_held(self):
        self.verify_quit('no profile')

    def test_quit_guest_while_reads_are_held(self):
        self.verify_quit('guest')

    def test_quit_profile_while_reads_are_held(self):
        self.verify_quit('profile')


if __name__ == '__main__':
    if not os.environ.get('WAKABA_IN_NETWORK'):
        enter_network()
    PROBE, SHIM = map(lambda p: Path(p).resolve(), sys.argv[1:3])
    del sys.argv[1:3]
    unittest.main()
