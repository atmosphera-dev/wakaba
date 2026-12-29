#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Readiness observer retirement and Wakaba notification policy."""
import http.server
import json
from pathlib import Path
import os
import sys
import tempfile
import threading
import unittest
import urllib.parse

from ownnetwork import MODES, Wakaba, enter_network
from test_filtersfirst import wait_for

PAGE = b'''<!doctype html><title>Native compatibility</title>
<button id="notice" style="position:absolute;left:0;top:60px;width:240px;height:40px">
Ask for notifications</button>
<script>
const say = value => fetch('/say?' + encodeURIComponent(value));
notice.onclick = async () => {
  const permission = await Notification.requestPermission();
  const shown = await new Promise(resolve => {
    try {
      const notification = new Notification('Not permitted');
      notification.onshow = () => { notification.close(); resolve(true); };
      notification.onerror = () => resolve(false);
    } catch (_) { resolve(false); }
  });
  say(JSON.stringify({permission, shown, secure: isSecureContext}));
};
addEventListener('load', () => say('ready'));
</script>'''


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path.startswith('/say?'):
            self.server.events.append(urllib.parse.unquote(self.path.partition('?')[2]))
        body = PAGE if self.path.startswith('/page') else b'ok'
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


class NativeCompatibility(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        cls.server.events = []
        cls.server.daemon_threads = True
        cls.worker = threading.Thread(target=cls.server.serve_forever)
        cls.worker.start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.worker.join()
        cls.server.server_close()

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.root = Path(self.folder.name)
        self.probe = None
        self.addCleanup(self.end_probe)

    def end_probe(self):
        if self.probe:
            self.probe.end()
            self.probe = None

    def start(self, mode):
        self.end_probe()
        self.server.events.clear()
        home = self.root / f'case{len(list(self.root.iterdir()))}'
        home.mkdir()
        self.probe = Wakaba(home, PROBE)
        self.probe.open(mode, f'http://localhost:{self.server.server_port}/page')
        wait_for(lambda: 'ready' in self.server.events)
        self.probe.send('when drawn', text="fetch('/say?drawn')")
        wait_for(lambda: 'drawn' in self.server.events)

    def stop(self):
        self.assertEqual(self.probe.stop(), 0)
        self.end_probe()

    def json_event(self, field):
        for event in self.server.events:
            if event.startswith('{'):
                value = json.loads(event)
                if field in value:
                    return value
        return None

    def test_observer_can_be_cleared_after_native_lock(self):
        self.start('profile')
        result = self.probe.ask('observe')
        self.assertTrue(result['ok'])
        self.assertTrue(result['sharing'])
        self.probe.send('lock profile')
        self.assertFalse(self.probe.wait('locking')['context'])
        self.assertTrue(self.probe.wait('locked')['ok'])
        result = self.probe.ask('stop observing')
        self.assertTrue(result['unavailable'])
        self.assertTrue(result['ok'])
        self.stop()

    def test_notifications_remain_ungranted_in_all_modes(self):
        for mode in MODES:
            with self.subTest(mode=mode):
                self.start(mode)
                self.probe.send('click', x=40, y=80)
                result = wait_for(lambda: self.json_event('permission'))
                self.assertTrue(result['secure'])
                self.assertNotEqual(result['permission'], 'granted')
                self.assertFalse(result['shown'])
                if mode == 'profile':
                    self.probe.send('lock profile')
                    self.assertFalse(self.probe.wait('locking')['context'])
                    self.assertTrue(self.probe.wait('locked')['ok'])
                self.stop()


if __name__ == '__main__':
    if not os.environ.get('WAKABA_IN_NETWORK'):
        enter_network()
    PROBE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
