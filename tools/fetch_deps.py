#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fetch the prebuilt dependencies listed in pins.json.

Each entry ends up in <cache-dir>/<name>-<version>-<platform>/, holding the
extracted archive in files/ and the sha256 it came from in a file next to it.
"""

import argparse
import hashlib
import http.client
import json
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parent.parent
FIELDS = ('name', 'version', 'platform', 'url', 'sha256')
CHUNK = 1 << 20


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
    names = [entry_dir_name(entry) for entry in entries]
    if len(set(names)) != len(names):
        raise FetchError(f'cannot use {path}: the same dependency is listed twice')
    return entries


def check_entry(entry):
    for field in FIELDS:
        if not isinstance(entry[field], str):
            raise ValueError(f'{field} is not text')
    for field in ('name', 'version', 'platform'):
        if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._+-]*', entry[field]):
            raise ValueError(f'bad {field}: {entry[field]!r}')
    if not re.fullmatch(r'[0-9a-f]{64}', entry['sha256']):
        raise ValueError(f'bad sha256: {entry["sha256"]!r}')


def entry_dir_name(entry):
    return f'{entry["name"]}-{entry["version"]}-{entry["platform"]}'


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


def put_in_place(staged, destination):
    """Rename staged to destination, keeping the old copy if that fails."""
    if not destination.exists():
        staged.rename(destination)
        return
    with tempfile.TemporaryDirectory(dir=destination.parent, prefix='.old-') as old:
        previous = Path(old) / 'previous'
        destination.rename(previous)
        try:
            staged.rename(destination)
        except OSError:
            previous.rename(destination)
            raise


def fetch_entry(entry, cache_dir):
    """Make one entry present; return its directory of extracted files."""
    destination = cache_dir / entry_dir_name(entry)
    files = destination / 'files'
    if installed_hash(destination) == entry['sha256']:
        print(f'{destination.name}: already present', file=sys.stderr)
        return files

    cache_dir.mkdir(parents=True, exist_ok=True)
    # The download and the extraction live in a sibling of the destination, so
    # any failure removes both and the final rename stays on one filesystem.
    with tempfile.TemporaryDirectory(dir=cache_dir, prefix='.fetch-') as temporary:
        archive = Path(temporary) / 'archive.tar.zst'
        print(f'{destination.name}: downloading {entry["url"]}', file=sys.stderr)
        actual = download(entry['url'], archive)
        if actual != entry['sha256']:
            raise FetchError(
                f'{destination.name}: sha256 mismatch\n'
                f'  pinned:     {entry["sha256"]}\n'
                f'  downloaded: {actual}'
            )
        staged = Path(temporary) / 'staged'
        (staged / 'files').mkdir(parents=True)
        extract(archive, staged / 'files')
        (staged / 'sha256').write_text(actual + '\n', encoding='utf-8')
        put_in_place(staged, destination)
    print(f'{destination.name}: ready', file=sys.stderr)
    return files


def content_root(files):
    """Return the archive's single top-level directory, or files itself."""
    children = list(files.iterdir())
    if len(children) == 1 and children[0].is_dir():
        return children[0]
    return files


def fetch_all(pins, cache_dir):
    """Fetch every entry; return the settings to build with, by name."""
    settings = {}
    for entry in load_pins(pins):
        files = fetch_entry(entry, cache_dir)
        if entry['name'] == 'alloy-sdk':
            settings['ALLOY_SDK_DIR'] = content_root(files)
    return settings


def main(arguments=None):
    parser = argparse.ArgumentParser(description='Fetch the dependencies listed in pins.json.')
    parser.add_argument('--pins', type=Path, default=ROOT / 'pins.json')
    parser.add_argument('--cache-dir', type=Path, default=ROOT / '.deps')
    options = parser.parse_args(arguments)
    try:
        settings = fetch_all(options.pins, options.cache_dir.resolve())
    except (FetchError, OSError) as error:
        print(f'error: {error}', file=sys.stderr)
        return 1
    for name, value in settings.items():
        print(f'{name}={value}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
