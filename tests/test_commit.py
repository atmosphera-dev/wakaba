#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Usage: test_commit.py <cmake>."""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent.parent / 'cmake' / 'Commit.cmake'

cmake = 'cmake'


@unittest.skipUnless(shutil.which('git'), 'needs git')
class CommitTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.header = self.root / 'out' / 'commit.h'
        self.header.parent.mkdir()
        # Whatever is around the test's folder doesn't count.
        self.environment = dict(os.environ, GIT_CEILING_DIRECTORIES=str(self.root),
                                GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM='1')

    def git(self, folder, *arguments):
        command = ['git', '-c', 'user.name=Kid', '-c', 'user.email=kid@example.org', *arguments]
        return subprocess.run(command, cwd=folder, env=self.environment, check=True,
                              capture_output=True, text=True).stdout.strip()

    def checkout(self):
        folder = self.root / 'checkout'
        folder.mkdir()
        self.git(folder, 'init', '-q')
        (folder / 'file').write_text('one')
        self.git(folder, 'add', 'file')
        self.git(folder, 'commit', '-qm', 'One')
        return folder

    def commit(self, source, *arguments):
        command = [cmake, f'-DSOURCE={source}', f'-DHEADER={self.header}', *arguments, '-P', SCRIPT]
        subprocess.run(command, env=self.environment, check=True)
        text = self.header.read_text()
        self.assertRegex(text, '^#define WAKABA_COMMIT ".*"\n$')
        return text.split('"')[1]

    def test_checkout(self):
        folder = self.checkout()
        head = self.git(folder, 'rev-parse', 'HEAD')
        self.assertEqual(self.commit(folder), head[:10])
        self.git(folder, 'tag', '-a', 'v1', '-m', 'v1')
        self.assertEqual(self.commit(folder), head[:10])
        (folder / 'new').touch()
        self.assertEqual(self.commit(folder), head[:10])
        (folder / 'file').write_text('two')
        self.assertEqual(self.commit(folder), head[:10] + '+')

    def test_without_history(self):
        folder = self.root / 'plain'
        folder.mkdir()
        self.assertEqual(self.commit(folder), '')
        self.assertEqual(self.commit(folder, '-DCOMMIT=abc'), 'abc')

    def test_inside_another_checkout(self):
        folder = self.checkout() / 'wakaba'
        folder.mkdir()
        self.assertEqual(self.commit(folder), '')

    def test_unchanged_header_is_not_touched(self):
        folder = self.checkout()
        self.commit(folder)
        os.utime(self.header, (1000, 1000))
        self.commit(folder)
        self.assertEqual(self.header.stat().st_mtime, 1000)


if __name__ == '__main__':
    if len(sys.argv) > 1:
        cmake = sys.argv.pop(1)
    unittest.main()
