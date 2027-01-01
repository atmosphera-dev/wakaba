#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

import contextlib
import hashlib
import io
import json
import os
import re
import shutil
import stat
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


class ToolTest(unittest.TestCase):
    """Runs the tool with pins and a cache of its own."""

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

    def run_tool(self, *entries, arguments=()):
        self.pins.write_text(json.dumps({'dependencies': list(entries)}))
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = fetch_deps.main(
                ['--pins', str(self.pins), '--cache-dir', str(self.cache), *arguments])
        return code, out.getvalue(), err.getvalue()

    def cache_contents(self):
        return sorted(re.sub(r'-[0-9a-f]{64}$', '', path.name) for path in self.cache.iterdir())


class FetchDepsTest(ToolTest):
    def assert_refused(self, members):
        archive = self.make_archive('hostile', members)
        code, out, err = self.run_tool(self.entry(archive))
        self.assertEqual(code, 1)
        self.assertEqual(out, '')
        self.assertIn('cannot extract', err)
        self.assertEqual(self.cache_contents(), [])

    def test_fetches_and_prints_sdk_dir(self):
        entry = self.entry(self.make_files_archive('sdk', SDK))
        code, out, _ = self.run_tool(entry)
        self.assertEqual(code, 0)
        sdk = self.cache.resolve() / fetch_deps.entry_dir_name(entry) / 'files/sdk-1'
        self.assertEqual(out, f'ALLOY_SDK_DIR={sdk}\n')
        self.assertEqual((sdk / 'include/api.h').read_text(), 'v1')
        self.assertEqual((sdk / 'lib/libcef.so').read_text(), 'binary')
        self.assertEqual(self.cache_contents(), ['alloy-sdk-1-linux-x64'])

    def test_archive_without_single_top_directory(self):
        archive = self.make_files_archive('flat', {'include/api.h': 'v1', 'lib/libcef.so': 'b'})
        entry = self.entry(archive)
        _, out, _ = self.run_tool(entry)
        self.assertEqual(
            out, f'ALLOY_SDK_DIR={self.cache.resolve() / fetch_deps.entry_dir_name(entry) / "files"}\n'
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

    def test_changed_pin_keeps_the_previous_copy(self):
        _, old_output, _ = self.run_tool(
            self.entry(self.make_files_archive('old', SDK | {'sdk-1/gone': 'x'})))
        old_sdk = Path(old_output.strip().removeprefix('ALLOY_SDK_DIR='))
        new = self.make_files_archive('new', SDK | {'sdk-1/include/api.h': 'v2'})
        code, out, _ = self.run_tool(self.entry(new))
        self.assertEqual(code, 0)
        sdk = Path(out.strip().removeprefix('ALLOY_SDK_DIR='))
        self.assertEqual((sdk / 'include/api.h').read_text(), 'v2')
        self.assertFalse((sdk / 'gone').exists())
        self.assertNotEqual(sdk, old_sdk)
        self.assertEqual((old_sdk / 'include/api.h').read_text(), 'v1')
        self.assertTrue((old_sdk / 'gone').exists())
        self.assertEqual(self.cache_contents(), ['alloy-sdk-1-linux-x64'] * 2)

    def test_changed_cached_tree_is_refused(self):
        entry = self.entry(self.make_files_archive('sdk', SDK))
        _, out, _ = self.run_tool(entry)
        sdk = Path(out.strip().removeprefix('ALLOY_SDK_DIR='))
        (sdk / 'include/api.h').write_text('changed after extraction')
        code, out, err = self.run_tool(entry)
        self.assertEqual(code, 1)
        self.assertEqual(out, '')
        self.assertIn('cached dependency changed', err)

    def test_group_writable_cache_is_refused(self):
        entry = self.entry(self.make_files_archive('sdk', SDK))
        self.cache.mkdir(mode=0o777)
        self.cache.chmod(0o777)
        try:
            code, out, err = self.run_tool(entry)
            self.assertEqual(code, 1)
            self.assertEqual(out, '')
            self.assertIn('writable by another user', err)
        finally:
            self.cache.chmod(0o700)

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

    def test_existing_entry_is_never_replaced(self):
        destination = self.root / 'destination'
        destination.mkdir()
        (destination / 'old').touch()
        with self.assertRaises(fetch_deps.FetchError):
            fetch_deps.put_in_place(self.root / 'missing', destination)
        self.assertTrue((destination / 'old').exists())

    def test_fetch_owns_creation_permissions(self):
        executable, content = file_member('sdk-1/bin/tool', 'tool')
        executable.mode = 0o755
        entry = self.entry(self.make_archive('modes', [
            file_member('sdk-1/include/api.h', 'header'), (executable, content),
            link_member('sdk-1/bin/current', 'tool'),
        ]))
        original_cache = self.cache
        for mask in (0o002, 0o022, 0o077, 0o777):
            with self.subTest(umask=oct(mask)):
                self.cache = original_cache / f'mask-{mask:o}' / 'cache'
                old = os.umask(mask)
                try:
                    code, _, err = self.run_tool(entry)
                    self.assertEqual(code, 0, err)
                    observed = os.umask(mask)
                    self.assertEqual(observed, mask)
                    destination = self.cache / fetch_deps.entry_dir_name(entry)
                    for path in [self.cache.parent, self.cache, destination,
                                 *destination.rglob('*')]:
                        if not path.is_symlink():
                            self.assertEqual(stat.S_IMODE(path.stat().st_mode) & 0o022, 0, path)
                    tool = destination / 'files/sdk-1/bin/tool'
                    self.assertEqual(tool.stat().st_mode & 0o111, 0o111)
                    self.assertEqual((tool.parent / 'current').read_text(), 'tool')
                    self.assertEqual(self.run_tool(entry)[0], 0)
                finally:
                    os.umask(old)
        self.cache = original_cache

    def test_creation_permissions_restore_after_failure(self):
        entry = self.entry(self.make_files_archive('bad-mode', SDK), sha256='a' * 64)
        old = os.umask(0o002)
        try:
            self.assertEqual(self.run_tool(entry)[0], 1)
            self.assertEqual(os.umask(0o002), 0o002)
        finally:
            os.umask(old)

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
        self.assertEqual([entry['name'] for entry in entries], ['alloy-sdk', 'wakaba-lists'])


class ListsTest(ToolTest):
    """The filter lists, which come from a commit of a Git repository."""

    INDEX = """# Generated by a tool.
alloy_data_files = [
  "//brave/alloy/data/lists/catalog.json",
  "//brave/alloy/data/licenses/easy.txt",
]
"""
    FILES = {
        'data/files.gni': INDEX,
        'data/lists/catalog.json': '[]',
        'data/licenses/easy.txt': 'terms',
        'data/lists/sources/easy.txt': 'does not ship',
        'tools/update.py': 'does not ship',
        'LICENSE.md': 'notice',
        'LICENSES/Easy.txt': 'text',
    }
    SHIPPED = ['LICENSE.md', 'LICENSES/Easy.txt', 'data/licenses/easy.txt',
               'data/lists/catalog.json']

    def setUp(self):
        super().setUp()
        self.repository = self.root / 'lists'
        self.repository.mkdir()
        self.git('init', '--quiet')

    def git(self, *arguments):
        environment = os.environ | {'GIT_CONFIG_GLOBAL': os.devnull}
        for who in ('AUTHOR', 'COMMITTER'):
            environment |= {f'GIT_{who}_NAME': 'Test', f'GIT_{who}_EMAIL': 'test@example.org'}
        return subprocess.run(
            ['git', '-C', str(self.repository), *arguments],
            check=True, capture_output=True, text=True, env=environment,
        ).stdout.strip()

    def commit(self, files):
        """Make these files the next commit, and return its id."""
        for path in self.repository.iterdir():
            if path.name != '.git':
                shutil.rmtree(path) if path.is_dir() else path.unlink()
        for name, text in files.items():
            path = self.repository / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
        self.git('add', '--all')
        commit = self.git('commit-tree', '-m', 'Lists', self.git('write-tree'))
        self.git('update-ref', 'HEAD', commit)
        return commit

    @staticmethod
    def sums(files):
        return ''.join(
            f'{hashlib.blake2b(files[name].encode(), digest_size=32).hexdigest()}  {name}\n'
            for name in ListsTest.SHIPPED
        )

    def lists_entry(self, commit, files=None, **changes):
        return {
            'name': 'wakaba-lists',
            'version': '1',
            'platform': 'any',
            'commit': commit,
            'sha256': hashlib.sha256(self.sums(files or self.FILES).encode()).hexdigest(),
        } | changes

    def fetch(self, entry):
        return self.run_tool(entry, arguments=['--repository', str(self.repository)])

    def shipped(self, folder):
        return sorted(str(path.relative_to(folder)) for path in folder.rglob('*')
                      if path.is_file())

    def test_files_that_ship(self):
        entry = self.lists_entry(self.commit(self.FILES))
        code, out, _ = self.fetch(entry)
        self.assertEqual(code, 0)
        folder = self.cache.resolve() / fetch_deps.entry_dir_name(entry) / 'files'
        self.assertEqual(out, f'WAKABA_LISTS_DIR={folder}\n')
        self.assertEqual(self.shipped(folder), sorted([*self.SHIPPED, 'B2SUMS']))
        self.assertEqual((folder / 'B2SUMS').read_text(), self.sums(self.FILES))
        self.assertEqual((folder / 'data/lists/catalog.json').read_text(), '[]')

    def test_lists_creation_permissions(self):
        entry = self.lists_entry(self.commit(self.FILES))
        for mask in (0o002, 0o022, 0o777):
            with self.subTest(umask=oct(mask)):
                self.cache = self.root / f'cache-{mask:o}'
                old = os.umask(mask)
                try:
                    code, _, err = self.fetch(entry)
                    self.assertEqual(code, 0, err)
                    destination = self.cache / fetch_deps.entry_dir_name(entry)
                    for path in [destination, *destination.rglob('*')]:
                        self.assertEqual(path.stat().st_mode & 0o022, 0, path)
                    self.assertEqual(self.fetch(entry)[0], 0)
                finally:
                    os.umask(old)

    def test_pinned_commit_and_not_what_is_checked_out(self):
        pinned = self.commit(self.FILES)
        self.commit(self.FILES | {'data/lists/catalog.json': '["newer"]'})
        (self.repository / 'data/lists/catalog.json').write_text('["edited"]')
        code, out, _ = self.fetch(self.lists_entry(pinned))
        self.assertEqual(code, 0)
        folder = Path(out.strip().removeprefix('WAKABA_LISTS_DIR='))
        self.assertEqual((folder / 'data/lists/catalog.json').read_text(), '[]')

    def test_address_in_the_pin(self):
        entry = self.lists_entry(self.commit(self.FILES), repository=self.repository.as_uri())
        code, out, _ = self.run_tool(entry)
        self.assertEqual(code, 0)
        self.assertIn('WAKABA_LISTS_DIR=', out)

    def test_without_an_address(self):
        sdk = self.entry(self.make_files_archive('sdk', SDK))
        code, out, err = self.run_tool(sdk, self.lists_entry(self.commit(self.FILES)))
        self.assertEqual(code, 0)
        self.assertNotIn('WAKABA_LISTS_DIR', out)
        self.assertIn('ALLOY_SDK_DIR', out)
        self.assertIn('no public address yet', err)
        self.assertEqual(self.cache_contents(), ['alloy-sdk-1-linux-x64'])

    def test_other_content_than_pinned(self):
        changed = self.FILES | {'data/lists/catalog.json': '["other"]'}
        code, out, err = self.fetch(self.lists_entry(self.commit(changed), self.FILES))
        self.assertEqual((code, out), (1, ''))
        self.assertIn('sha256 mismatch', err)
        self.assertEqual(self.cache_contents(), [])

    def test_commit_that_is_not_there(self):
        self.commit(self.FILES)
        code, _, err = self.fetch(self.lists_entry('0' * 40))
        self.assertEqual(code, 1)
        self.assertIn('git fetch failed', err)

    def test_unusable_index(self):
        without = {name: text for name, text in self.FILES.items() if name != 'data/files.gni'}
        for name, files in {
            'none': without,
            'empty': self.FILES | {'data/files.gni': 'alloy_data_files = []'},
            'other folder': self.FILES | {
                'data/files.gni': self.INDEX + '  "//brave/alloy/tools/update.py",\n'},
            'missing file': self.FILES | {
                'data/files.gni': self.INDEX + '  "//brave/alloy/data/gone.txt",\n'},
            'outside': self.FILES | {
                'data/files.gni': self.INDEX + '  "//brave/alloy/data/../../up.txt",\n'},
        }.items():
            with self.subTest(name):
                code, out, _ = self.fetch(self.lists_entry(self.commit(files)))
                self.assertEqual((code, out), (1, ''))
                self.assertEqual(self.cache_contents(), [])

    def test_links_do_not_ship(self):
        self.commit(self.FILES)
        (self.repository / 'LICENSES/link').symlink_to('/etc/passwd')
        self.git('add', '--all')
        commit = self.git('commit-tree', '-m', 'Lists', self.git('write-tree'))
        self.git('update-ref', 'HEAD', commit)
        code, out, _ = self.fetch(self.lists_entry(commit))
        self.assertEqual(code, 0)
        folder = Path(out.strip().removeprefix('WAKABA_LISTS_DIR='))
        self.assertNotIn('LICENSES/link', self.shipped(folder))

    def test_refuses_malformed_lists_pins(self):
        entry = self.lists_entry('a' * 40)
        no_commit = {key: value for key, value in entry.items() if key != 'commit'}
        for bad in (no_commit, entry | {'commit': 'main'}, entry | {'repository': 1}):
            with self.subTest(bad=bad):
                code, _, err = self.fetch(bad)
                self.assertEqual(code, 1)
                self.assertIn('cannot use', err)


if __name__ == '__main__':
    unittest.main()
