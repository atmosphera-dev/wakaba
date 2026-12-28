# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Shared checks that must not turn incomplete browser evidence into a pass."""

import time
import unittest


def require_complete_scan(unread):
    if unread:
        raise unittest.SkipTest(f"memory scan was incomplete: {unread}")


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
