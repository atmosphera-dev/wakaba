#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Blocking providers hold browsing; link cleaning may finish after protection."""
import json
import os
from pathlib import Path
import sys
import tempfile
import time
import unittest

from ownnetwork import MODES, ORDINARY, SITES, TRACKERS, Names, Wakaba, enter_network
from test_filtersfirst import Connections, Server, wait_for

NATIVE_LOADING, NATIVE_READY = 2, 3
HEALTH_WORKING = 1


def blocking_ready(probe):
    state = probe.ask('readiness')
    return state if all(value == NATIVE_READY for value in state['states'][:3]) else None


def health_settled(probe):
    signals = probe.ask('context signals')
    return signals if signals['health'] == HEALTH_WORKING else None


class ProviderDependenciesTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.names = Names()
        cls.pages, cls.trackers, cls.ordinary = Server(SITES), Server(TRACKERS), Server(ORDINARY)

    def verify_provider(self, provider, mode):
        for server in (self.pages, self.trackers, self.ordinary):
            server.requests.clear()
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            hold = root / 'hold'
            hold.mkdir()
            capture = Connections()
            probe = Wakaba(root, PROBE, {
                'LD_PRELOAD': str(SHIM), 'WAKABA_TEST_PROVIDER': provider,
                'WAKABA_TEST_PROVIDER_HOLD': str(hold)})
            try:
                probe.open(mode, 'http://www.example.com/page?fbclid=held')
                wait_for(lambda: list(hold.glob('held.*')))
                if provider == 'local':
                    state = wait_for(lambda: blocking_ready(probe))
                    self.assertEqual(state['states'][3], NATIVE_LOADING)
                    wait_for(lambda: '/say?complete' in self.pages.requests)
                    self.assertTrue(probe.ask('status')['blockingReady'])
                    self.assertFalse(probe.ask('link rules')['ready'])
                    self.assertIn('/page?fbclid=held', self.pages.requests)
                    self.assertEqual(self.trackers.requests, [])
                    before_signals = probe.ask('context signals')
                else:
                    # Observe several watcher turns while this native read stays held.
                    for _ in range(10):
                        self.assertFalse(probe.ask('status')['blockingReady'])
                        time.sleep(.05)
                    self.assertEqual(self.pages.requests, [])
                capture.flush()
                connections = list(capture.values)
                released = time.time_ns()
                self.assertEqual([ip for _, ip in connections if ip == TRACKERS], [])
                if provider != 'local':
                    self.assertEqual([ip for when, ip in connections
                                      if when < released and ip in (SITES, TRACKERS, ORDINARY)], [])
                (hold / 'release').touch()
                wait_for(lambda: '/say?complete' in self.pages.requests)
                wait_for(lambda: probe.ask('link rules')['ready'])
                settled_signals = wait_for(lambda: health_settled(probe))
                if provider == 'local':
                    self.assertEqual(settled_signals['ready'], before_signals['ready'])
                    self.assertEqual(self.pages.requests.count('/page?fbclid=held'), 1)
                    self.assertEqual(self.pages.requests.count('/say?complete'), 1)
                self.assertEqual(self.trackers.requests, [])
                probe.send('go on', url='http://www.example.org/page?fbclid=released')
                wait_for(lambda: '/page' in self.pages.requests)
                self.assertNotIn('/page?fbclid=released', self.pages.requests)
                self.assertEqual(probe.stop(), 0)
                capture.flush()
                self.assertEqual([ip for _, ip in capture.values if ip == TRACKERS], [])
                if report := os.environ.get('WAKABA_FILTERS_FIRST_REPORT'):
                    with open(report, 'a') as output:
                        output.write(json.dumps({
                            'test': self.id(), 'provider': provider, 'mode': mode,
                            'released_ns': released, 'before_release': connections,
                            'pages': self.pages.requests, 'trackers': self.trackers.requests}) + '\n')
            finally:
                (hold / 'release').touch()
                probe.end()
                capture.close()

    def verify_modes(self, provider):
        for mode in MODES:
            with self.subTest(mode=mode):
                self.verify_provider(provider, mode)

    def test_resources_hold_browsing(self):
        self.verify_modes('resources')

    def test_catalog_holds_browsing(self):
        self.verify_modes('catalog')

    def test_filters_hold_browsing(self):
        self.verify_modes('filters')

    def test_local_data_does_not_hold_blocking(self):
        self.verify_modes('local')


if __name__ == '__main__':
    if not os.environ.get('WAKABA_IN_NETWORK'):
        enter_network()
    PROBE, SHIM = (Path(argument).resolve() for argument in sys.argv[1:3])
    del sys.argv[1:3]
    unittest.main()
