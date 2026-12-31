# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Shared checks that must not turn incomplete browser evidence into a pass."""

import struct
import time
import unittest

PAGE = 4096
# In /proc/PID/pagemap, since Linux 6.15: there is no memory behind this page. The C library puts
# such pages before the stack of each thread.
GUARD = 1 << 58


def read_memory(memory, maps, unread, pagemap=None):
    """The readable mappings one after the other, as start, content and name. What could not be
    read is added to unread. With the pagemap of the process a mapping that can't be read as a
    whole is read page by page."""
    for line in maps:
        parts = line.split(maxsplit=5)
        if "r" not in parts[1]:
            continue
        start, end = (int(part, 16) for part in parts[0].split("-"))
        where = parts[5] if len(parts) > 5 else "unnamed"
        # Kernel-provided addresses that /proc/pid/mem cannot read, even when
        # maps advertises read access. Ordinary mappings, including vdso, count.
        if where in ("[vvar]", "[vvar_vclock]", "[vsyscall]"):
            continue
        description = f"{parts[0]} {where}"
        try:
            memory.seek(start)
            content = memory.read(end - start)
        except (OSError, ValueError, OverflowError) as error:
            if pagemap:
                yield from read_pages(memory, start, end, where, unread, pagemap)
            else:
                unread.append(f"{description}: {error}")
            continue
        if len(content) != end - start and pagemap:
            yield from read_pages(memory, start, end, where, unread, pagemap)
            continue
        if len(content) != end - start:
            unread.append(f"{description}: read {len(content)} of {end - start} bytes")
        yield start, content, where


def read_pages(memory, start, end, where, unread, pagemap):
    """The same for one mapping: what lies together in one piece, so that nothing is missed that
    goes from one page to the next. Only pages with nothing behind them may be left out."""
    piece, missing = [], 0
    for at in range(start, end, PAGE):
        try:
            memory.seek(at)
            page = memory.read(PAGE)
        except (OSError, ValueError, OverflowError):
            page = b""
        if len(page) == PAGE:
            piece.append(page)
            continue
        if piece:
            yield at - len(piece) * PAGE, b"".join(piece), where
            piece = []
        pagemap.seek(at // PAGE * 8)
        entry = pagemap.read(8)
        if len(entry) != 8 or not struct.unpack("<Q", entry)[0] & GUARD:
            missing += 1
    if piece:
        yield end - len(piece) * PAGE, b"".join(piece), where
    if missing:
        unread.append(f"{start:x}-{end:x} {where}: {missing} pages")


def scan_memory(memory, maps, patterns, process, pagemap=None):
    """Search readable mappings and account for every attempted read."""
    places, unread = [], []
    for start, content, where in read_memory(memory, maps, unread, pagemap):
        for form, pattern in patterns.items():
            at = content.find(pattern)
            while at >= 0:
                around = content[max(0, at - 32):at + len(pattern) + 32]
                places.append({"process": process, "form": form, "in": where,
                               "at": hex(start + at), "around": repr(around)})
                at = content.find(pattern, at + 1)
    return places, unread


SCANS = 10


def scan_until_complete(search):
    """Searches again while something could not be read: a process that is just ending, or
    memory that is just given back. What is found counts each time."""
    places, unread = search()
    for _ in range(SCANS - 1):
        if not unread:
            break
        time.sleep(1)
        found, unread = search()
        places = places + found
    return places, unread


def at_rest(look, patience, quiet=5):
    """What look() sees when it has seen the same for so many seconds. Alloy still makes and
    removes files after it has said that something is done."""
    end = time.monotonic() + patience
    seen, since = look(), time.monotonic()
    while time.monotonic() - since < quiet:
        if time.monotonic() > end:
            raise AssertionError("never came to rest")
        time.sleep(0.1)
        now = look()
        if now != seen:
            seen, since = now, time.monotonic()
    return seen


def require_complete_scan(unread):
    if unread:
        raise unittest.SkipTest(f"memory scan was incomplete: {unread}")


def proof_exit_code(result):
    """Preserve failures and expose incomplete proof to CTest as a skip."""
    if not result.wasSuccessful():
        return 1
    return 77 if result.skipped else 0


def require_stored_outcome(state, observation, expected, locked_itself=False):
    if state == "Locked" and observation is None:
        return
    if state == "Unlocked" and observation == expected:
        return
    if state == "Unlocked" and observation is None and locked_itself:
        return
    raise AssertionError(f"damaged profile returned {state}: {observation!r}")


def retry_click(send, acknowledged, patience, clock=time.monotonic, wait=time.sleep):
    deadline = clock() + patience
    while not acknowledged():
        remaining = deadline - clock()
        if remaining <= 0:
            raise AssertionError("the page did not acknowledge the click")
        send()
        wait(min(3, remaining))


def windows_owned_by(windows, pid):
    return [window for window in windows if window.get("pid") == pid]
