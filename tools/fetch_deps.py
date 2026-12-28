#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fetch the dependencies listed in pins.json.

Each entry ends up in <cache-dir>/<name>-<version>-<platform>-<sha256>/, holding the
files in files/ and the pinned sha256 in a file next to it.

There are two kinds. An archive has a url, and the sha256 is the archive's. The
filter lists come from a commit of a Git repository; their sha256 is that of
B2SUMS, a list of all files that ship, which Wakaba checks at each start.
The repository is the entry's own, or the one given with --repository.
"""

import argparse
import contextlib
import fcntl
import hashlib
import http.client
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
import urllib.request
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parent.parent
FIELDS = ('name', 'version', 'platform', 'sha256')
CHUNK = 1 << 20

LISTS = 'wakaba-lists'
# In the repository of the lists: names the data that ships, for a build of Alloy.
LISTS_INDEX = 'data/files.gni'
LISTS_INDEX_ENTRY = re.compile(r'^  "//brave/alloy/(data/[^"]*)",$', re.MULTILINE)
# What says under which terms it ships.
LISTS_NOTICES = ('COPYING', 'COPYING.LESSER', 'LICENSE.md', 'LICENSES', 'REUSE.toml')
SUMS = 'B2SUMS'


class FetchError(Exception):
    pass


def load_pins(path):
    """Return the entries of a pins file, refusing malformed ones."""
    try:
        entries = json.loads(Path(path).read_text(encoding='utf-8'))['dependencies']
        for entry in entries:
            check_entry(entry)
    except (OSError, ValueError, KeyError, TypeError) as error:
        raise FetchError(f'cannot use {path}: {error!r}') from error
    names = [(entry['name'], entry['version'], entry['platform']) for entry in entries]
    if len(set(names)) != len(names):
        raise FetchError(f'cannot use {path}: the same dependency is listed twice')
    return entries


def check_entry(entry):
    source = ('commit',) if entry['name'] == LISTS else ('url',)
    for field in FIELDS + source:
        if not isinstance(entry[field], str):
            raise ValueError(f'{field} is not text')
    if not isinstance(entry.get('repository', ''), str):
        raise ValueError('repository is not text')
    if 'commit' in source and not re.fullmatch(r'[0-9a-f]{40}', entry['commit']):
        raise ValueError(f'bad commit: {entry["commit"]!r}')
    for field in ('name', 'version', 'platform'):
        if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._+-]*', entry[field]):
            raise ValueError(f'bad {field}: {entry[field]!r}')
    if not re.fullmatch(r'[0-9a-f]{64}', entry['sha256']):
        raise ValueError(f'bad sha256: {entry["sha256"]!r}')


def entry_dir_name(entry):
    return f'{entry["name"]}-{entry["version"]}-{entry["platform"]}-{entry["sha256"]}'


def require_trusted_path(path):
    """The cache owner is trusted; other users must not be able to change it."""
    info = path.lstat()
    if info.st_uid not in (0, os.geteuid()):
        raise FetchError(f'cache is owned by another user: {path}')
    if not stat.S_ISLNK(info.st_mode) and info.st_mode & 0o022:
        raise FetchError(f'cache is writable by another user: {path}')


@contextlib.contextmanager
def locked_cache(cache_dir):
    cache_dir.mkdir(mode=0o700, parents=True, exist_ok=True)
    require_trusted_path(cache_dir)
    for parent in cache_dir.resolve().parents:
        info = parent.stat()
        if info.st_uid not in (0, os.geteuid()):
            raise FetchError(f'cache parent is owned by another user: {parent}')
        if not info.st_mode & stat.S_ISVTX:
            require_trusted_path(parent)
    descriptor = os.open(cache_dir, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        fcntl.flock(descriptor, fcntl.LOCK_EX)
        yield
    finally:
        os.close(descriptor)


def tree_manifest(files):
    """Describe the complete extracted tree, including links and executable bits."""
    manifest = {}
    root = files.resolve()
    require_trusted_path(files)
    for path in sorted(files.rglob('*')):
        require_trusted_path(path)
        info = path.lstat()
        name = path.relative_to(files).as_posix()
        if path.is_symlink():
            if not path.resolve().is_relative_to(root):
                raise FetchError(f'cached link leaves the dependency: {path}')
            manifest[name] = ['link', os.readlink(path)]
        elif path.is_file():
            with path.open('rb') as source:
                digest = hashlib.file_digest(source, 'sha256').hexdigest()
            manifest[name] = ['file', digest, info.st_mode & 0o111]
        elif path.is_dir():
            manifest[name] = ['directory']
        else:
            raise FetchError(f'unsupported cached file: {path}')
    return manifest


def verify_cached_tree(destination):
    require_trusted_path(destination)
    require_trusted_path(destination / 'sha256')
    require_trusted_path(destination / 'tree.json')
    try:
        expected = json.loads((destination / 'tree.json').read_text(encoding='utf-8'))
        if tree_manifest(destination / 'files') != expected:
            raise FetchError(f'cached dependency changed: {destination}')
    except (OSError, ValueError) as error:
        raise FetchError(f'cannot verify cached dependency {destination}: {error}') from error


def installed_hash(destination):
    """Return the sha256 an extracted entry came from, or None."""
    try:
        return (destination / 'sha256').read_text(encoding='utf-8').strip()
    except FileNotFoundError:
        return None


def download(url, target):
    """Download url to target and return the sha256 of what arrived."""
    digest = hashlib.sha256()
    try:
        with urllib.request.urlopen(url) as response, open(target, 'wb') as output:
            while chunk := response.read(CHUNK):
                digest.update(chunk)
                output.write(chunk)
    except (OSError, http.client.HTTPException) as error:
        raise FetchError(f'cannot download {url}: {error}') from error
    return digest.hexdigest()


def member_filter(member, destination):
    """Refuse members outside the destination; tarfile checks links and types."""
    path = PurePosixPath(member.name)
    if path.is_absolute() or '..' in path.parts:
        raise tarfile.OutsideDestinationError(member, member.name)
    return tarfile.data_filter(member, destination)


def extract(archive, destination):
    """Extract a .tar.zst archive into the existing directory destination."""
    try:
        process = subprocess.Popen(['zstd', '-dcq', '--', str(archive)], stdout=subprocess.PIPE)
    except FileNotFoundError as error:
        raise FetchError('the zstd command is not installed') from error
    with process:
        try:
            with tarfile.open(fileobj=process.stdout, mode='r|') as tar:
                tar.extractall(destination, filter=member_filter)
            # tar stops at its end marker; let zstd finish and check the rest.
            while process.stdout.read(CHUNK):
                pass
        except (tarfile.TarError, OSError) as error:
            process.kill()
            raise FetchError(f'cannot extract {archive.name}: {error}') from error
    if process.returncode != 0:
        raise FetchError(f'cannot extract {archive.name}: zstd failed')


def git(folder, *arguments):
    """Run git in a folder and return what it writes."""
    # Asks for nothing: a repository that needs a password is a mistake.
    environment = os.environ | {'GIT_TERMINAL_PROMPT': '0'}
    try:
        return subprocess.run(
            ['git', '-C', str(folder), *arguments],
            check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=environment,
        ).stdout
    except FileNotFoundError as error:
        raise FetchError('the git command is not installed') from error
    except subprocess.CalledProcessError as error:
        reason = error.stderr.decode(errors='replace').strip()
        raise FetchError(f'git {arguments[0]} failed: {reason}') from error


def files_of_commit(repository, commit, temporary):
    """Return the regular files of a commit, by path.

    Nothing is checked out, so no file of the repository can have a say in it.
    """
    bare = temporary / 'repository.git'
    bare.mkdir()
    git(bare, 'init', '--quiet', '--bare')
    git(bare, 'fetch', '--quiet', '--depth=1', '--no-tags', '--', repository, commit)
    contents = {}
    with tarfile.open(fileobj=io.BytesIO(git(bare, 'archive', '--format=tar', commit))) as tar:
        for member in tar:
            if member.isfile():
                contents[member.name] = tar.extractfile(member).read()
    return contents


def shipped_lists(contents):
    """Return the files that ship, out of all files of the lists' repository."""
    index = contents.get(LISTS_INDEX, b'').decode()
    names = LISTS_INDEX_ENTRY.findall(index)
    if not names or len(names) != index.count('//brave/alloy/'):
        raise FetchError(f'cannot read {LISTS_INDEX}')
    names += [name for name in contents if name.split('/')[0] in LISTS_NOTICES]
    missing = [name for name in names if name not in contents]
    if missing:
        raise FetchError(f'the commit has no {missing[0]}')
    return {name: contents[name] for name in names}


def checksums(contents):
    """Return what b2sum --length=256 would say about the files, sorted by name.

    Wakaba reads all of them at each start, and Qt is several times slower with SHA-256.
    """
    return ''.join(
        f'{hashlib.blake2b(contents[name], digest_size=32).hexdigest()}  {name}\n'
        for name in sorted(contents)
    ).encode()


def stage_lists(entry, repository, temporary, files):
    """Put the files of the lists that ship into the existing directory files."""
    contents = shipped_lists(files_of_commit(repository, entry['commit'], temporary))
    sums = checksums(contents)
    check_hash(entry, hashlib.sha256(sums).hexdigest())
    for name, content in (contents | {SUMS: sums}).items():
        path = files / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)


def stage_archive(entry, temporary, files):
    """Download an archive and extract it into the existing directory files."""
    archive = temporary / 'archive.tar.zst'
    check_hash(entry, download(entry['url'], archive))
    extract(archive, files)


def check_hash(entry, actual):
    if actual != entry['sha256']:
        raise FetchError(
            f'{entry_dir_name(entry)}: sha256 mismatch\n'
            f'  pinned: {entry["sha256"]}\n'
            f'  actual: {actual}'
        )


def put_in_place(staged, destination):
    """Publish a new, content-addressed entry. Existing builds keep their tree."""
    if destination.exists() or destination.is_symlink():
        raise FetchError(f'will not replace a cached dependency: {destination}')
    staged.rename(destination)


@contextlib.contextmanager
def private_creations():
    """The single-threaded fetcher owns its output modes, not the caller's umask.

    New directories are 0700 and ordinary files 0600; tarfile's data filter
    preserves safe archive executable modes. Existing cache paths are only
    checked, never chmodded into being trusted.
    """
    previous = os.umask(0o077)
    try:
        yield
    finally:
        os.umask(previous)


def fetch_entry(entry, cache_dir, repository=None):
    with private_creations(), locked_cache(cache_dir):
        return fetch_locked_entry(entry, cache_dir, repository)


def fetch_locked_entry(entry, cache_dir, repository=None):
    """Make one entry present; return its directory of files.

    Without anywhere to get it from, return None.
    """
    destination = cache_dir / entry_dir_name(entry)
    files = destination / 'files'
    if installed_hash(destination) == entry['sha256']:
        verify_cached_tree(destination)
        print(f'{destination.name}: already present', file=sys.stderr)
        return files
    source = (repository or entry.get('repository')) if entry['name'] == LISTS else entry['url']
    if not source:
        print(f'{destination.name}: left out, it has no public address yet. '
              f'Give a local one with --repository.', file=sys.stderr)
        return None
    if destination.exists() or destination.is_symlink():
        raise FetchError(f'incomplete cached dependency; remove it explicitly: {destination}')

    cache_dir.mkdir(parents=True, exist_ok=True)
    # The download and the extraction live in a sibling of the destination, so
    # any failure removes both and the final rename stays on one filesystem.
    with tempfile.TemporaryDirectory(dir=cache_dir, prefix='.fetch-') as temporary:
        temporary = Path(temporary)
        print(f'{destination.name}: fetching from {source}', file=sys.stderr)
        staged = temporary / 'staged'
        (staged / 'files').mkdir(parents=True)
        if entry['name'] == LISTS:
            stage_lists(entry, source, temporary, staged / 'files')
        else:
            stage_archive(entry, temporary, staged / 'files')
        (staged / 'sha256').write_text(entry['sha256'] + '\n', encoding='utf-8')
        (staged / 'tree.json').write_text(
            json.dumps(tree_manifest(staged / 'files'), sort_keys=True), encoding='utf-8')
        put_in_place(staged, destination)
    print(f'{destination.name}: ready', file=sys.stderr)
    return files


def content_root(files):
    """Return the archive's single top-level directory, or files itself."""
    children = list(files.iterdir())
    if len(children) == 1 and children[0].is_dir():
        return children[0]
    return files


def fetch_all(pins, cache_dir, repository=None):
    """Fetch every entry; return the settings to build with, by name."""
    settings = {}
    for entry in load_pins(pins):
        files = fetch_entry(entry, cache_dir, repository)
        if entry['name'] == 'alloy-sdk':
            settings['ALLOY_SDK_DIR'] = content_root(files)
        elif entry['name'] == LISTS and files:
            settings['WAKABA_LISTS_DIR'] = files
    return settings


def main(arguments=None):
    parser = argparse.ArgumentParser(description='Fetch the dependencies listed in pins.json.')
    parser.add_argument('--pins', type=Path, default=ROOT / 'pins.json')
    parser.add_argument('--cache-dir', type=Path, default=ROOT / '.deps')
    parser.add_argument('--repository', type=Path, metavar='FOLDER',
                        help=f'a local copy of the {LISTS} repository, used instead of its address')
    options = parser.parse_args(arguments)
    repository = str(options.repository.resolve()) if options.repository else None
    try:
        settings = fetch_all(options.pins, options.cache_dir.resolve(), repository)
    except (FetchError, OSError) as error:
        print(f'error: {error}', file=sys.stderr)
        return 1
    for name, value in settings.items():
        print(f'{name}={value}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
