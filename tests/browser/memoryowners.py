# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Whose a piece of memory in a process of Wakaba is.

Qt puts the texts of Wakaba behind a header with the number of those that hold it. The
allocator of Alloy, which all of the process uses, writes the next free block and its inverse
to the start of a block that was given back, and leaves the rest as it was. Everything else is
Alloy's own.
"""

import collections
import struct

OURS = "ours"
RELEASED = "given back to the allocator"
# Longer texts than that are not looked for.
FARTHEST = 4 * 1024 * 1024
MOST_HOLDERS = 1 << 20
KNOWN_FLAGS = 3

Copy = collections.namedtuple("Copy", "process owner form address around")


def is_released(head):
    """Whether a block with these first 16 bytes is in the list of the free ones."""
    following, inverse = struct.unpack("<QQ", head)
    return inverse == ~following & (2 ** 64 - 1)


def holds(head, needed, unit):
    """Whether this is the header of a text of Qt that somebody holds, with room for so much."""
    holders, flags, room = struct.unpack("<iIq", head)
    return 0 < holders < MOST_HOLDERS and flags <= KNOWN_FLAGS and \
        needed <= room * unit < FARTHEST * 4


def is_text(content, unit):
    """Without control characters. The messages of Alloy have some between their texts, and
    numbers in them that look like a header of Qt."""
    if len(content) % unit:
        return False
    wide = memoryview(content).cast("H" if unit == 2 else "B")
    return all(letter >= 32 or letter in (9, 10, 13) for letter in wide)


def owner_of(content, at, length, unit, region):
    """Of the text at this place in a region of memory: by the nearest start of a block before."""
    if "JSGCHeap" in region:
        return OURS
    if region.startswith("[stack"):
        return "left on the stack"
    if region.startswith("/"):
        return "Alloy's " + region.rsplit("/", 1)[1].removesuffix(" (deleted)")
    first = at - at % 16
    for start in range(first, max(-1, first - FARTHEST), -16):
        head = content[start:start + 16]
        if len(head) == 16:
            if is_released(head):
                return RELEASED
            if start + 16 <= at and holds(head, at + length - start - 16, unit) \
                    and is_text(content[start + 16:at], unit):
                return OURS
    return "Alloy's own"


def process_kind(command):
    """What a process does, by its command line. Some processes write theirs with spaces."""
    words = command.replace(b"\0", b" ").decode(errors="replace").split()
    values = dict(word[2:].split("=", 1) for word in words if word.startswith("--") and "=" in word)
    kind = values.get("type", "browser")
    if kind == "utility" and "utility-sub-type" in values:
        kind += " " + values["utility-sub-type"].split(".")[0]
    return kind


def copies_in(content, start, region, text, process):
    """All copies of a text in this region of a process, as Qt and as Alloy write texts."""
    found = []
    forms = ("utf-8", text.encode(), 1), ("utf-16", text.encode("utf-16-le"), 2)
    for form, pattern, unit in forms:
        at = content.find(pattern)
        while at >= 0:
            owner = owner_of(content, at, len(pattern), unit, region) if process == "browser" \
                else "Alloy's " + process
            around = content[max(0, at - 160):at + len(pattern) + 80]
            found.append(Copy(process, owner, form, start + at, around))
            at = content.find(pattern, at + 1)
    return found
