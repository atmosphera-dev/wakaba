// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

// The outline around an element's box, on whole pixels. No box, no outline.
function outlineAround(box, distance) {
    if (box.width <= 0 || box.height <= 0)
        return Qt.rect(0, 0, 0, 0)
    const left = Math.round(box.x - distance)
    const top = Math.round(box.y - distance)
    return Qt.rect(left, top, Math.round(box.x + box.width + distance) - left,
                   Math.round(box.y + box.height + distance) - top)
}

// The part of a box that shows in an area of the given size; empty when none does.
function visiblePart(box, width, height) {
    const left = Math.max(0, box.x)
    const top = Math.max(0, box.y)
    const right = Math.min(width, box.x + box.width)
    const bottom = Math.min(height, box.y + box.height)
    if (right <= left || bottom <= top)
        return Qt.rect(0, 0, 0, 0)
    return Qt.rect(left, top, right - left, bottom - top)
}

// How wide each tab is when they share the available width, between narrow and wide.
function tabWidth(available, count, gap, narrow, wide) {
    if (count === 0)
        return wide
    const share = Math.floor((available - gap * (count - 1)) / count)
    return Math.max(narrow, Math.min(wide, share))
}

// The length of a row of equal things with a gap between them.
function rowLength(count, width, gap) {
    return count === 0 ? 0 : count * (width + gap) - gap
}

// Where to scroll from offset so that a part of the content is in the shown length,
// moving as little as possible. Of a part that is too long the start is shown.
function scrolledToShow(offset, shown, start, length) {
    if (start < offset || length > shown)
        return start
    return Math.max(offset, start + length - shown)
}

// How wide the page side is, so that neither side gets narrower than minimum.
function pageWidth(available, ratio, minimum) {
    if (available <= 2 * minimum)
        return Math.round(available / 2)
    return Math.round(Math.min(available - minimum, Math.max(minimum, available * ratio)))
}

// The margin at both sides of a leaf: less when there is little room.
function leafMargin(width) {
    return width < 480 ? 18 : 34
}

// Whether an item is another one or somewhere in it.
function isInside(item, other) {
    for (let place = item; place; place = place.parent) {
        if (place === other)
            return true
    }
    return false
}
