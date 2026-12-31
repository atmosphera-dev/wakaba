# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Shared checks that must not turn incomplete browser evidence into a pass."""

import time
import unittest


def read_memory(memory, maps, unread):
    """The readable mappings one after the other, as start, content and name. What could not be
    read is added to unread."""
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
            unread.append(f"{description}: {error}")
            continue
        if len(content) != end - start:
            unread.append(f"{description}: read {len(content)} of {end - start} bytes")
        yield start, content, where


def scan_memory(memory, maps, patterns, process):
    """Search readable mappings and account for every attempted read."""
    places, unread = [], []
    for start, content, where in read_memory(memory, maps, unread):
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
