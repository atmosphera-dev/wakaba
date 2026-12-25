#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

import contextlib
import hashlib
import io
import json
import subprocess
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'tools'))

import fetch_deps  # noqa: E402

SDK = {'sdk-1/include/api.h': 'v1', 'sdk-1/lib/libcef.so': 'binary'}


def file_member(name, text):
    member = tarfile.TarInfo(name)
    data = text.encode()
    member.size = len(data)
    return member, io.BytesIO(data)


def link_member(name, target, kind=tarfile.SYMTYPE):
    member = tarfile.TarInfo(name)
    member.type = kind
    member.linkname = target
    return member, None


class FetchDepsTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.cache = self.root / 'cache'
        self.pins = self.root / 'pins.json'

    def make_archive(self, name, members):
        tar_path = self.root / f'{name}.tar'
        with tarfile.open(tar_path, 'w') as tar:
            for member, data in members:
                tar.addfile(member, data)
        archive = self.root / f'{name}.tar.zst'
        subprocess.run(['zstd', '-qf', '--rm', str(tar_path), '-o', str(archive)], check=True)
        return archive

    def make_files_archive(self, name, files):
        return self.make_archive(name, [file_member(*item) for item in files.items()])

    def entry(self, archive, name='alloy-sdk', **changes):
        return {
            'name': name,
            'version': '1',
            'platform': 'linux-x64',
            'url': archive.as_uri(),
            'sha256': hashlib.sha256(archive.read_bytes()).hexdigest(),
        } | changes

    def run_tool(self, *entries):
        self.pins.write_text(json.dumps({'dependencies': list(entries)}))
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = fetch_deps.main(['--pins', str(self.pins), '--cache-dir', str(self.cache)])
        return code, out.getvalue(), err.getvalue()

    def cache_contents(self):
        return sorted(path.name for path in self.cache.iterdir())

    def assert_refused(self, members):
        archive = self.make_archive('hostile', members)
        code, out, err = self.run_tool(self.entry(archive))
        self.assertEqual(code, 1)
        self.assertEqual(out, '')
        self.assertIn('cannot extract', err)
        self.assertEqual(self.cache_contents(), [])

    def test_fetches_and_prints_sdk_dir(self):
        code, out, _ = self.run_tool(self.entry(self.make_files_archive('sdk', SDK)))
        self.assertEqual(code, 0)
        sdk = self.cache.resolve() / 'alloy-sdk-1-linux-x64/files/sdk-1'
        self.assertEqual(out, f'ALLOY_SDK_DIR={sdk}\n')
        self.assertEqual((sdk / 'include/api.h').read_text(), 'v1')
        self.assertEqual((sdk / 'lib/libcef.so').read_text(), 'binary')
        self.assertEqual(self.cache_contents(), ['alloy-sdk-1-linux-x64'])

    def test_archive_without_single_top_directory(self):
        archive = self.make_files_archive('flat', {'include/api.h': 'v1', 'lib/libcef.so': 'b'})
        _, out, _ = self.run_tool(self.entry(archive))
        self.assertEqual(
            out, f'ALLOY_SDK_DIR={self.cache.resolve() / "alloy-sdk-1-linux-x64/files"}\n'
        )

    def test_several_entries(self):
        sdk = self.make_files_archive('sdk', SDK)
        lists = self.make_files_archive('lists', {'data/list.txt': 'rules'})
        code, out, _ = self.run_tool(self.entry(sdk), self.entry(lists, name='lists'))
        self.assertEqual(code, 0)
        self.assertEqual(len(out.splitlines()), 1)
        self.assertEqual(self.cache_contents(), ['alloy-sdk-1-linux-x64', 'lists-1-linux-x64'])

    def test_present_entry_is_not_downloaded_again(self):
        archive = self.make_files_archive('sdk', SDK)
        entry = self.entry(archive)
        _, first, _ = self.run_tool(entry)
        archive.unlink()
        code, second, err = self.run_tool(entry)
        self.assertEqual(code, 0)
        self.assertEqual(first, second)
        self.assertIn('already present', err)

    def test_changed_pin_replaces_the_copy(self):
        self.run_tool(self.entry(self.make_files_archive('old', SDK | {'sdk-1/gone': 'x'})))
        new = self.make_files_archive('new', SDK | {'sdk-1/include/api.h': 'v2'})
        code, out, _ = self.run_tool(self.entry(new))
        self.assertEqual(code, 0)
        sdk = Path(out.strip().removeprefix('ALLOY_SDK_DIR='))
        self.assertEqual((sdk / 'include/api.h').read_text(), 'v2')
        self.assertFalse((sdk / 'gone').exists())
        self.assertEqual(self.cache_contents(), ['alloy-sdk-1-linux-x64'])

    def test_mismatch_keeps_existing_copy(self):
        good = self.entry(self.make_files_archive('sdk', SDK))
        _, out, _ = self.run_tool(good)
        sdk = Path(out.strip().removeprefix('ALLOY_SDK_DIR='))

        pinned = 'a' * 64
        tampered = self.make_files_archive('bad', {'sdk-1/include/api.h': 'tampered'})
        code, out, err = self.run_tool(self.entry(tampered, sha256=pinned))
        self.assertEqual(code, 1)
        self.assertEqual(out, '')
        self.assertIn(pinned, err)
        self.assertIn(hashlib.sha256(tampered.read_bytes()).hexdigest(), err)
        self.assertEqual((sdk / 'include/api.h').read_text(), 'v1')
        self.assertEqual(self.cache_contents(), ['alloy-sdk-1-linux-x64'])

    def test_mismatch_is_never_extracted(self):
        archive = self.make_files_archive('sdk', SDK)
        with mock.patch.object(fetch_deps, 'extract') as extract:
            code, _, _ = self.run_tool(self.entry(archive, sha256='b' * 64))
        self.assertEqual(code, 1)
        extract.assert_not_called()
        self.assertEqual(self.cache_contents(), [])

    def test_failed_download_keeps_existing_copy(self):
        good = self.entry(self.make_files_archive('sdk', SDK))
        self.run_tool(good)
        missing = (self.root / 'missing.tar.zst').as_uri()
        code, _, err = self.run_tool(good | {'url': missing, 'sha256': 'c' * 64})
        self.assertEqual(code, 1)
        self.assertIn('cannot download', err)
        self.assertEqual(self.cache_contents(), ['alloy-sdk-1-linux-x64'])

    def test_failed_rename_restores_existing_copy(self):
        destination = self.root / 'destination'
        destination.mkdir()
        (destination / 'old').touch()
        with self.assertRaises(OSError):
            fetch_deps.put_in_place(self.root / 'missing', destination)
        self.assertTrue((destination / 'old').exists())

    def test_damaged_archive(self):
        archive = self.make_files_archive('sdk', {'sdk-1/data': 'x' * 100000})
        archive.write_bytes(archive.read_bytes()[:-8])
        code, _, err = self.run_tool(self.entry(archive))
        self.assertEqual(code, 1)
        self.assertIn('cannot extract', err)
        self.assertEqual(self.cache_contents(), [])

    def test_refuses_parent_path(self):
        self.assert_refused([file_member('../escaped', 'x')])
        self.assertFalse((self.root / 'escaped').exists())

    def test_refuses_absolute_path(self):
        target = self.root / 'escaped'
        self.assert_refused([file_member(str(target), 'x')])
        self.assertFalse(target.exists())

    def test_refuses_links_leading_outside(self):
        outside = self.root / 'outside'
        outside.mkdir()
        (outside / 'secret').write_text('kept')
        for target in (str(outside), '../' * 8 + 'outside'):
            with self.subTest(target=target):
                self.assert_refused([link_member('link', target), file_member('link/new', 'x')])
        with self.subTest('hard link'):
            self.assert_refused([link_member('link', '../../../../outside/secret', tarfile.LNKTYPE)])
        self.assertEqual([path.name for path in outside.iterdir()], ['secret'])

    def test_keeps_links_inside(self):
        members = [file_member('sdk-1/lib/a.so.1', 'lib'), link_member('sdk-1/lib/a.so', 'a.so.1')]
        code, out, _ = self.run_tool(self.entry(self.make_archive('sdk', members)))
        self.assertEqual(code, 0)
        sdk = Path(out.strip().removeprefix('ALLOY_SDK_DIR='))
        self.assertEqual((sdk / 'lib/a.so').read_text(), 'lib')

    def test_refuses_malformed_pins(self):
        entry = self.entry(self.make_files_archive('sdk', SDK))
        no_url = {key: value for key, value in entry.items() if key != 'url'}
        for bad in (
            entry | {'name': '../up'},
            entry | {'version': 'a/b'},
            entry | {'sha256': 'ABC'},
            entry | {'version': 1},
            no_url,
            'text',
        ):
            with self.subTest(bad=bad):
                code, _, err = self.run_tool(bad)
                self.assertEqual(code, 1)
                self.assertIn('cannot use', err)
        self.assertEqual(self.run_tool(entry, entry)[0], 1)
        self.assertFalse(self.cache.exists())

    def test_repository_pins_are_valid(self):
        entries = fetch_deps.load_pins(fetch_deps.ROOT / 'pins.json')
        self.assertIn('alloy-sdk', [entry['name'] for entry in entries])


if __name__ == '__main__':
    unittest.main()
