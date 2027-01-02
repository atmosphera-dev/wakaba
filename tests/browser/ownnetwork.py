# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""Runs windowprobe in a network of its own, for test_contexts.py and test_lists.py.

The names of real trackers and sites lead to servers in the test, and everything that
anybody tries to reach is seen, so no one else is contacted.
"""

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
from pathlib import Path

SKIPPED = 77
PATIENCE = 60
MODES = ('no profile', 'guest', 'profile')
# Where the program keeps the one that a test may make.
PROFILE = 'profiles'

# Each address is a server here. Nothing answers at the last one, where all other names lead.
SITES, TRACKERS, ORDINARY, WRAPPER, NAMES, NOWHERE = (f'198.51.100.{i}' for i in range(1, 7))
HOSTS = {
    'localhost': '127.0.0.1',
    'www.example.com': SITES,
    'www.example.org': SITES,
    # A name with an umlaut, the way the engine looks for it.
    'xn--mnchen-3ya.example.org': SITES,
    # The lists have rules for elements of this site.
    'www.familyhandyman.com': SITES,
    'sb.scorecardresearch.com': TRACKERS,
    'static.hotjar.com': TRACKERS,
    'friendly.example.net': ORDINARY,
    'go.skimresources.com': WRAPPER,
}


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


class Wakaba:
    """The program, with a home of its own."""

    def __init__(self, home, program, extra_environment=None, arguments=()):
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
        environment.update(extra_environment or {})
        for name in ('home', 'tmp', 'run'):
            (self.home / name).mkdir(mode=0o700)
        self.events = queue.Queue()
        self.process = subprocess.Popen(
            [*as_user(), str(program), str(self.home), *arguments], env=environment, text=True,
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
