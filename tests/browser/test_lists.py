#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""The filter lists with the real Alloy: test_lists.py <windowprobe> [test...]

Or test_lists.py --installed <wakaba> [test...], on an AT-SPI-enabled niri desktop.
That mode exercises the actual installed executable, including a launcher symlink.

Runs in a network of its own; see ownnetwork.py. Where that can't be made, it is skipped.

WAKABA_IDLE_SECONDS says how long to watch a window that does nothing. Set WAKABA_REPORT
to a file to get what was reached meanwhile.
"""

import hashlib
import http.server
import json
import os
import shutil
import sys
import tempfile
import threading
import time
import unittest
import urllib.parse
from pathlib import Path

from proofchecks import retry_click

from ownnetwork import (MODES, ORDINARY, PATIENCE, PROFILE, SITES, SKIPPED, TRACKERS, WRAPPER,
                        Names, Wakaba, Wire, enter_network)

# Sites tell what they see to their own server, as the tracker's name must not matter.
PAGE = '''<!doctype html><meta charset="utf-8"><title>Volcano</title>
<style>body { margin: 0 } div, a { display: block; height: 50px }</style>
<a href="%s">Next</a>
<div class="ad">Buy this<img src="/picture.png" alt=""></div>
<a class="link" href="https://go.hpyrdr.com/">And this
<img src="http://friendly.example.net/picture.png" alt=""></a>
<div class="story">Lava</div>
<script src="http://sb.scorecardresearch.com/beacon.js"></script>
<script src="http://static.hotjar.com/c/hotjar-1.js"></script>
<script src="http://friendly.example.net/library.js"></script>
<script>
const say = what => fetch('/say?' + encodeURIComponent(what));
const shown = name => getComputedStyle(document.querySelector(name)).display;
let before = '';
setInterval(() => {
    const now = `ad ${shown('.ad')}, link ${shown('.link')}, story ${shown('.story')}`;
    if (now !== before)
        say(before = now);
}, 100);
addEventListener('pointerdown', () => say('pressed'));
say('here ' + location.href);
</script>'''


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True
    requests = []

    def __init__(self, address):
        super().__init__((address, 80), Handler)
        threading.Thread(target=self.serve_forever, daemon=True).start()


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        Server.requests.append(urllib.parse.unquote(f'{self.headers["Host"]}{self.path}'))
        path = urllib.parse.urlsplit(self.path)
        body = b''
        if path.path == '/page':
            body = (PAGE % urllib.parse.unquote(path.query)).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def page(link='http://www.example.org/other', site='www.example.com'):
    return f'http://{site}/page?{urllib.parse.quote(link, safe="")}'


class ListsNetworkTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.wire = Wire()
        cls.names = Names()
        cls.servers = [Server(address) for address in (SITES, TRACKERS, ORDINARY, WRAPPER)]

    def setUp(self):
        folder = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.forget()

    def forget(self):
        self.wire.seen.clear()
        self.names.asked.clear()
        Server.requests.clear()

    def wait_for(self, condition, what):
        end = time.monotonic() + PATIENCE
        while not (found := condition()):
            if time.monotonic() > end:
                self.fail(f'waited in vain for {what}; last: {Server.requests[-8:]}')
            time.sleep(0.02)
        return found

    def wait_for_request(self, text):
        return self.wait_for(
            lambda: next((one for one in list(Server.requests) if text in one), None), text)

    def contacted(self, address):
        return [found for found in list(self.wire.seen) if found[2] == address]


class ListsTest(ListsNetworkTest):
    def start(self, lists=None):
        """Start the program, with other lists beside it if they are given. None are given
        with a path that doesn't exist."""
        home = self.folder / f'home{len(list(self.folder.iterdir()))}'
        home.mkdir()
        wakaba = Wakaba(home, self.program_with(lists) if lists else PROBE)
        self.addCleanup(wakaba.end)
        return wakaba

    def program_with(self, lists):
        """The same program in a folder of its own, where it looks for what it needs."""
        folder = self.folder / f'bin{len(list(self.folder.iterdir()))}'
        folder.mkdir()
        for path in PROBE.parent.iterdir():
            if path.name.startswith(('wakaba', 'tst_')):
                continue
            if path != PROBE:
                (folder / path.name).symlink_to(path.resolve())
        shutil.copy2(PROBE, folder)
        if lists.exists():
            (folder / 'wakaba-lists').symlink_to(lists)
        return folder / PROBE.name

    # Trackers and what is not one, elements, and the source of the page.

    def test_first_page_and_new_tab_hide_initial_ads(self):
        sources = []
        for mode in MODES:
            for intact in (True, False):
                with self.subTest(mode=mode, intact=intact):
                    self.forget()
                    wakaba = self.start(None if intact else self.folder / 'none')
                    display = 'none' if intact else 'block'
                    address = page(site='www.familyhandyman.com')
                    wakaba.open(mode, address)
                    expected = f'familyhandyman.com/say?ad {display}, link {display}, story block'
                    for new_tab in (False, True):
                        if new_tab:
                            self.forget()
                            wakaba.send('new tab', url=address)
                        self.wait_for_request(expected)
                        first_layout = next(one for one in Server.requests if '/say?ad ' in one)
                        self.assertEqual(first_layout, 'www.' + expected)
                        sources.append(self.wait_for(
                            lambda: self.whole_source(wakaba, attributes=True), 'the source'))
                        self.assertIn('class="ad"', sources[-1])
                        self.assertIn('src="/picture.png"', sources[-1])
                        self.assertIn('Buy this', sources[-1])
                    self.assertEqual(wakaba.stop(), 0)
        self.assertEqual(len(sources), 4 * len(MODES))
        self.assertEqual(len(set(sources)), 1, sources)

    def test_requests(self):
        wakaba = self.start()
        for mode in MODES:
            with self.subTest(mode):
                self.forget()
                # The first page of all, too: nothing gets out while the lists are read.
                wakaba.open(mode, page())
                self.wait_for_request('friendly.example.net/library.js')
                self.wait_for_request('/say?here')
                self.assertEqual(self.contacted(TRACKERS), [])
                self.assertNotEqual(self.contacted(ORDINARY), [])
                self.assertEqual(wakaba.ask('notice')['text'], '')
        self.assertEqual(wakaba.stop(), 0)
        # The engine would write a copy of the lists there, and the window would stand still.
        profile = sum(path.stat().st_size for path in (wakaba.home / PROFILE).rglob('*'))
        self.assertLess(profile, 5_000_000)

    def test_elements(self):
        sources = {}
        for lists in (None, self.folder / 'none'):
            wakaba = self.start(lists)
            shown = 'none' if lists is None else 'block'
            for mode in MODES:
                with self.subTest(mode, lists=lists is None):
                    self.forget()
                    wakaba.open(mode, page())
                    self.wait_for_request('www.example.com/say?here')
                    self.wait_for_request(f'www.example.com/say?ad block, link {shown}, story block')
                    # The rule for the link is for all sites.
                    wakaba.send('go on', url=page(site='www.example.org'))
                    self.wait_for_request(f'www.example.org/say?ad block, link {shown}, story')
                    # The ad has one for this site.
                    wakaba.send('go on', url=page(site='www.familyhandyman.com'))
                    self.wait_for_request(f'familyhandyman.com/say?ad {shown}, link {shown}, story')
                    sources[mode, lists is None] = self.wait_for(
                        lambda: self.whole_source(wakaba), 'the source')
            self.assertEqual(wakaba.stop(), 0)
        # Hiding something leaves no trace in the source.
        self.assertEqual(len(sources), 2 * len(MODES))
        self.assertEqual(len(set(sources.values())), 1, sources)

    @staticmethod
    def whole_source(wakaba, attributes=False):
        """The source once all of the page has arrived there."""
        text = wakaba.ask('source', attributes=attributes)['text']
        return text if 'Buy this' in text and text.count('<script>') == 4 else None

    def test_links(self):
        there = urllib.parse.quote('http://www.example.org/there', safe='')
        links = {
            'parameters': ('http://www.example.org/?fbclid=1&a=2&gclid=3', 'www.example.org/?a=2'),
            'wrapper': (f'http://go.skimresources.com/?id=1&url={there}', 'www.example.org/there'),
        }
        wakaba = self.start()
        wakaba.open('no profile', page())
        # The engine reads these rules only once pages have been quiet for some seconds.
        self.wait_for(lambda: wakaba.ask('link rules')['ready'] or time.sleep(0.2),
                      'the rules for links')
        for mode in MODES:
            for kind, (link, clean) in links.items():
                with self.subTest(f'{mode}: {kind}'):
                    self.assertEqual(self.leads_to(wakaba, mode, link), [clean])
                    self.assertEqual(self.contacted(WRAPPER), [])
        self.assertEqual(wakaba.stop(), 0)

    def leads_to(self, wakaba, mode, link):
        """What is asked for, besides the page itself, when somebody clicks the link."""
        self.forget()
        wakaba.open(mode, page(link))
        self.wait_for_request('/say?here')

        def found():
            return [one for one in list(Server.requests)
                    if one.startswith(('www.example.org/', 'go.skimresources.com/'))
                    and not one.endswith('/favicon.ico')]
        # A page that was only just drawn doesn't take a click yet. A second click on the
        # same link would be another case: the engine doesn't unwrap that, to end circles.
        retry_click(lambda: wakaba.send('click', x=20, y=20),
                    lambda: any('/say?pressed' in one for one in list(Server.requests)), PATIENCE)
        self.wait_for(found, link)
        # In case somebody else is contacted, too.
        time.sleep(1)
        return found()

    # What the window says when it can't block anything.

    def assert_unprotected(self, lists):
        wakaba = self.start(lists)
        for mode in MODES:
            with self.subTest(mode):
                self.forget()
                wakaba.open(mode, page())
                self.wait_for_request('/say?here')
                self.assertNotEqual(self.contacted(TRACKERS), [])
                self.assertIn("can't block ads and trackers", wakaba.ask('notice')['text'])
        self.assertEqual(wakaba.stop(), 0)

    def damaged(self, change):
        lists = self.folder / 'lists'
        shutil.copytree(LISTS, lists)
        change(lists)
        return lists

    def test_without_lists(self):
        self.assert_unprotected(self.folder / 'none')

    def test_damaged_lists(self):
        def change(lists):
            catalog = json.loads((lists / 'data/lists/catalog/list_catalog.json').read_text())
            component = catalog[0]['list_text_component']['component_id']
            path = lists / f'data/lists/components/{component}/list.txt'
            path.write_bytes(path.read_bytes().replace(b'scorecard', b'scorecorn', 1))
        self.assert_unprotected(self.damaged(change))

    def test_other_version(self):
        def change(lists):
            # Complete, but not what the program was built for.
            path, sums = lists / 'LICENSE.md', lists / 'B2SUMS'
            before = hashlib.blake2b(path.read_bytes(), digest_size=32).hexdigest()
            path.write_text('other terms')
            after = hashlib.blake2b(path.read_bytes(), digest_size=32).hexdigest()
            assert before in sums.read_text()
            sums.write_text(sums.read_text().replace(before, after))
        self.assert_unprotected(self.damaged(change))

    # And what happens when nothing happens.

    def test_nothing_by_itself(self):
        seconds = int(os.environ.get('WAKABA_IDLE_SECONDS', 20))
        for lists in (None, self.folder / 'none'):
            for mode in MODES:
                with self.subTest(mode, lists=lists is None):
                    self.forget()
                    begin = time.monotonic()
                    wakaba = self.start(lists)
                    wakaba.open(mode, 'http://www.example.com/quiet')
                    self.wait_for_request('www.example.com/quiet')
                    time.sleep(seconds)
                    self.assertEqual(wakaba.stop(), 0)
                    seen, asked = list(self.wire.seen), list(self.names.asked)
                    self.report(mode=mode, lists=lists is None, seconds=seconds,
                                contacted=[(round(when - begin, 1), *what)
                                           for when, *what in seen],
                                names=[(round(when - begin, 1), *what) for when, *what in asked],
                                requests=list(Server.requests))
                    self.assertEqual({found[2] for found in seen}, {SITES})
                    self.assertEqual(asked, [])

    @staticmethod
    def report(**what):
        if path := os.environ.get('WAKABA_REPORT'):
            with open(path, 'a') as file:
                file.write(json.dumps(what) + '\n')


class InstalledListsTest(ListsNetworkTest):
    @classmethod
    def setUpClass(cls):
        from installedlists import skip_reason

        if reason := skip_reason():
            raise unittest.SkipTest(reason)
        super().setUpClass()

    def start(self, program, address=None):
        from installedlists import InstalledWakaba

        wakaba = InstalledWakaba(self.folder / f'home{len(list(self.folder.iterdir()))}',
                                 program, address)
        self.addCleanup(wakaba.end)
        wakaba.ready()
        return wakaba

    def launcher(self):
        # A symlink outside the runtime directory, like /usr/local/bin/wakaba.
        launcher = self.folder / 'launchers' / 'wakaba'
        launcher.parent.mkdir()
        launcher.symlink_to(PROBE)
        return launcher

    def assert_protected(self, program):
        self.forget()
        wakaba = self.start(program, page())
        self.wait_for_request('friendly.example.net/library.js')
        self.wait_for_request('/say?here')
        self.assertEqual(wakaba.notice()['text'], '')
        self.assertEqual(self.contacted(TRACKERS), [])
        self.assertNotEqual(self.contacted(ORDINARY), [])
        self.assertEqual(wakaba.stop(), 0)

    def test_requests(self):
        self.assert_protected(PROBE)

    def test_launcher(self):
        self.assert_protected(self.launcher())

    def test_empty_launcher(self):
        wakaba = self.start(self.launcher())
        self.assertEqual(wakaba.notice()['text'], '')
        self.assertEqual(wakaba.stop(), 0)

    def test_missing_lists(self):
        # Only the executable is copied; the runtime is linked and the lists left out.
        runtime = PROBE.resolve().parent
        folder = self.folder / 'without-lists'
        folder.mkdir()
        for path in runtime.iterdir():
            if path.name != 'wakaba-lists':
                if path == PROBE.resolve():
                    shutil.copy2(path, folder / path.name)
                else:
                    (folder / path.name).symlink_to(path)
        self.forget()
        wakaba = self.start(folder / PROBE.name, page())
        self.wait_for_request('/say?here')
        self.wait_for_request('static.hotjar.com/c/hotjar-1.js')
        self.assertNotEqual(self.contacted(TRACKERS), [])
        self.assertIn("can't block ads and trackers", wakaba.notice()['text'])
        self.assertEqual(wakaba.stop(), 0)


def main():
    global PROBE, LISTS

    installed = sys.argv[1:2] == ['--installed']
    if not os.environ.get('WAKABA_IN_NETWORK'):
        enter_network()
    if installed:
        sys.argv.pop(1)
    PROBE = Path(sys.argv.pop(1)).absolute()
    LISTS = PROBE.resolve().parent / 'wakaba-lists'
    if not LISTS.exists():
        print('This test needs a build with the filter lists.')
        sys.exit(SKIPPED)
    unittest.main(defaultTest='InstalledListsTest' if installed else 'ListsTest')


if __name__ == '__main__':
    main()
