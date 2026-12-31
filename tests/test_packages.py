#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Whether packages/debian-13.txt has what Qt only loads while Wakaba runs.

Nothing links to such a plugin, so without its package Wakaba starts and only shows less.
"""

import platform
import re
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHOOSER = ROOT / 'src/app/ProfilePictureChooser.qml'

# Where Debian has what reads the pictures. Qt itself reads PNG.
READERS = {
    'gif': 'libqt6gui6',
    'jpeg': 'libqt6gui6',
    'jpg': 'libqt6gui6',
    'png': 'libqt6gui6',
    'svg': 'qt6-svg-plugins',
    'webp': 'qt6-image-formats-plugins',
}


def listed():
    lines = (ROOT / 'packages/debian-13.txt').read_text().splitlines()
    return [line for line in lines if line and not line.startswith('#')]


def offered_formats():
    """The picture formats that can be chosen for a profile."""
    images = re.search(r'Images \(([^)]*)\)', CHOOSER.read_text())
    return set(re.findall(r'\*\.(\w+)', images.group(1)))


def is_debian_13():
    try:
        system = platform.freedesktop_os_release()
    except OSError:
        return False
    return system.get('ID') == 'debian' and system.get('VERSION_ID') == '13'


def installed_by(packages):
    """What a bare Debian gets with these, without what is only recommended."""
    plan = subprocess.run(
        ['apt-get', '--simulate', '-o', 'Dir::State::status=/dev/null',
         '--no-install-recommends', 'install', *packages],
        capture_output=True, text=True, check=True).stdout
    return set(re.findall(r'^Inst (\S+)', plan, re.MULTILINE))


class PackagesTest(unittest.TestCase):
    def test_each_once(self):
        self.assertCountEqual(listed(), set(listed()))

    def test_a_reader_is_known_for_each_format(self):
        self.assertIn('png', offered_formats())
        self.assertLessEqual(offered_formats(), set(READERS))

    @unittest.skipUnless(is_debian_13() and shutil.which('apt-get'), 'needs Debian 13')
    def test_all_pictures_can_be_read(self):
        # The logo is an SVG.
        needed = {READERS[name] for name in offered_formats() | {'svg'}}
        self.assertLessEqual(needed, installed_by(listed()))


if __name__ == '__main__':
    unittest.main()
