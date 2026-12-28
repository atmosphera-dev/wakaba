#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""The filter lists with the real Alloy: test_lists.py <listsprobe> [test...]

Runs in a network of its own. The names of real trackers and sites lead to servers in this
script, and everything that anybody tries to reach is seen, so no one else is contacted.
Where such a network can't be made, it is skipped.

WAKABA_IDLE_SECONDS says how long to watch a window that does nothing. Set WAKABA_REPORT
to a file to get what was reached meanwhile.
"""

import hashlib
import http.server
import json
import os
import queue
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import urllib.parse
from pathlib import Path

SKIPPED = 77
PATIENCE = 60
MODES = ('no profile', 'guest', 'profile')
PROFILE = '5e0ef0a3-0b7c-4c57-8f2e-6a7f0c6f9b11'

# Each address is a server here. Nothing answers at the last one, where all other names lead.
SITES, TRACKERS, ORDINARY, WRAPPER, NAMES, NOWHERE = (f'198.51.100.{i}' for i in range(1, 7))
HOSTS = {
    'localhost': '127.0.0.1',
    'www.example.com': SITES,
    'www.example.org': SITES,
    # The lists have rules for elements of this site.
    'www.familyhandyman.com': SITES,
    'sb.scorecardresearch.com': TRACKERS,
    'static.hotjar.com': TRACKERS,
    'friendly.example.net': ORDINARY,
    'go.skimresources.com': WRAPPER,
}

# Sites tell what they see to their own server, as the tracker's name must not matter.
PAGE = '''<!doctype html><meta charset="utf-8"><title>Volcano</title>
<style>body { margin: 0 } div, a { display: block; height: 50px }</style>
<a href="%s">Next</a>
<div class="ad">Buy this<img src="http://friendly.example.net/picture.png" alt=""></div>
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


def enter_network():
    """Start this script again, as the owner of a network with nobody else in it."""
    folder = tempfile.mkdtemp()
    hosts, names = Path(folder, 'hosts'), Path(folder, 'resolv.conf')
    hosts.write_text(''.join(f'{address} {name}\n' for name, address in HOSTS.items()))
    names.write_text(f'nameserver {NAMES}\n')
    addresses = (SITES, TRACKERS, ORDINARY, WRAPPER, NAMES, NOWHERE)
    # What is sent to any other address goes to a device that drops it, but it is seen.
    script = f'''
set -e
ip link set lo up
for address in {' '.join(addresses)}; do ip address add $address/32 dev lo; done
ip link add outside type dummy
ip address add 203.0.113.2/24 dev outside
ip -6 address add 2001:db8::2/64 dev outside nodad
ip link set outside up
ip route add default via 203.0.113.1
ip -6 route add default via 2001:db8::1
mount --bind {hosts} /etc/hosts
mount --bind {names} /etc/resolv.conf
rm -r {folder}
exec "$@"
'''
    os.environ |= {'WAKABA_IN_NETWORK': '1', 'WAKABA_USER': f'{os.getuid()}:{os.getgid()}'}
    command = ['unshare', '--user', '--map-root-user', '--net', '--mount']
    if shutil.which('unshare') is None or subprocess.run([*command, 'true']).returncode != 0:
        print('This test needs unshare and user namespaces.')
        sys.exit(SKIPPED)
    os.execvp('unshare', [*command, 'bash', '-c', script, 'network',
                          sys.executable, '-B', *sys.argv])


def as_user():
    """What to put before a command, so that it runs as the user again and not as root."""
    user, group = os.environ['WAKABA_USER'].split(':')
    return ['unshare', '--user', f'--map-user={user}', f'--map-group={group}']


class Wire:
    """Sees every connection and every datagram, by whom ever they are."""

    def __init__(self):
        self.seen = []
        self.socket = socket.socket(socket.AF_PACKET, socket.SOCK_DGRAM, socket.htons(3))
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        while True:
            packet, (_, _, kind, *_) = self.socket.recvfrom(65535)
            if kind == socket.PACKET_OUTGOING and (found := self.target(packet)):
                self.seen.append((time.monotonic(), *found))

    @staticmethod
    def target(packet):
        """Who is contacted with it, or None when it belongs to something older."""
        version = packet[0] >> 4
        if version == 4:
            protocol, header = packet[9], (packet[0] & 15) * 4
            address = socket.inet_ntop(socket.AF_INET, packet[16:20])
        else:
            protocol, header = packet[6], 40
            address = socket.inet_ntop(socket.AF_INET6, packet[24:40])
        if protocol not in (socket.IPPROTO_TCP, socket.IPPROTO_UDP):
            # The kernel itself, looking for neighbors.
            return None
        source, port = struct.unpack('!HH', packet[header:header + 4])
        if protocol == socket.IPPROTO_UDP:
            # Answers of our own server are not a new contact.
            return None if source == 53 else ('udp', address, port)
        flags = packet[header + 13]
        return ('tcp', address, port) if flags & 0x12 == 0x02 else None


class Names:
    """Is asked for the names that are not in HOSTS, and leads them all nowhere."""

    def __init__(self):
        self.asked = []
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.bind((NAMES, 53))
        threading.Thread(target=self.answer, daemon=True).start()

    def answer(self):
        while True:
            question, sender = self.socket.recvfrom(4096)
            labels, position = [], 12
            while length := question[position]:
                labels.append(question[position + 1:position + 1 + length].decode())
                position += 1 + length
            kind = struct.unpack('!H', question[position + 1:position + 3])[0]
            self.asked.append((time.monotonic(), '.'.join(labels), kind))
            asked = question[12:position + 5]
            found = b'\xc0\x0c\0\x01\0\x01\0\0\0\x0a\0\x04' + socket.inet_aton(NOWHERE)
            head = question[:2] + b'\x81\x80\0\x01' + struct.pack('!H', kind == 1) + b'\0\0\0\0'
            self.socket.sendto(head + asked + (found if kind == 1 else b''), sender)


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


class Wakaba:
    """The program, with a home of its own."""

    def __init__(self, home, program):
        self.home = Path(home)
        environment = {
            'PATH': os.environ['PATH'],
            'HOME': str(self.home / 'home'),
            'TMPDIR': str(self.home / 'tmp'),
            'XDG_RUNTIME_DIR': str(self.home / 'run'),
            'QT_QPA_PLATFORM': 'offscreen',
            'QT_QUICK_BACKEND': 'software',
            'LC_ALL': 'C.UTF-8',
        }
        for name in ('home', 'tmp', 'run'):
            (self.home / name).mkdir(mode=0o700)
        self.events = queue.Queue()
        self.process = subprocess.Popen(
            [*as_user(), str(program), str(self.home / PROFILE)], env=environment, text=True,
            bufsize=1, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        threading.Thread(target=self.read, daemon=True).start()
        self.pid = self.wait('ready')['pid']

    def read(self):
        for line in self.process.stdout:
            self.events.put(json.loads(line))
        self.events.put({'event': 'end'})

    def send(self, do, **more):
        self.process.stdin.write(json.dumps({'do': do, **more}) + '\n')

    def wait(self, event):
        while (found := self.events.get(timeout=PATIENCE))['event'] != event:
            if found['event'] == 'end':
                raise AssertionError(f'it ended before {event}')
        return found

    def ask(self, what, **more):
        self.send(what, **more)
        return self.wait(what)

    def open(self, mode, address):
        if mode == 'profile' and not (self.home / PROFILE).exists():
            self.send('create profile')
            assert self.wait('created')['ok']
        self.send('open', mode=mode, url=address)

    def stop(self):
        self.send('stop')
        self.wait('stopped')
        return self.process.wait(PATIENCE)

    def end(self):
        """For when a test failed."""
        self.process.kill()
        self.process.wait()
        self.process.stdin.close()
        self.process.stdout.close()


def page(link='http://www.example.org/other', site='www.example.com'):
    return f'http://{site}/page?{urllib.parse.quote(link, safe="")}'


class ListsTest(unittest.TestCase):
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
            if path.name.startswith('wakaba') or path.name.startswith('tst_'):
                continue
            if path != PROBE:
                (folder / path.name).symlink_to(path.resolve())
        shutil.copy2(PROBE, folder)
        if lists.exists():
            (folder / 'wakaba-lists').symlink_to(lists)
        return folder / PROBE.name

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

    # Trackers and what is not one, elements, and the source of the page.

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
                    # Alloy 0.2.0 hides nothing on the first page of a window: it gives the
                    # rules to the empty document that was there before.
                    wakaba.open(mode, page())
                    self.wait_for_request('www.example.com/say?here')
                    # The rule for the link is for all sites. It is not one for a class, because
                    # Alloy misses those for what a page has from its beginning.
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
    def whole_source(wakaba):
        """The source once all of the page has arrived there."""
        text = wakaba.ask('source')['text']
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
                # Alloy 0.2.0 unwraps redirects only in password profiles.
                if kind == 'wrapper' and mode != 'profile':
                    continue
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
        while not any('/say?pressed' in one for one in list(Server.requests)):
            wakaba.send('click', x=20, y=20)
            time.sleep(3)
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


if __name__ == '__main__':
    if not os.environ.get('WAKABA_IN_NETWORK'):
        enter_network()
    PROBE = Path(sys.argv.pop(1)).absolute()
    LISTS = PROBE.parent / 'wakaba-lists'
    if not LISTS.exists():
        print('This test needs a build with the filter lists.')
        sys.exit(SKIPPED)
    unittest.main()
