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

// How wide the page side is, so that neither side gets narrower than minimum.
function pageWidth(available, ratio, minimum) {
    if (available <= 2 * minimum)
        return Math.round(available / 2)
    return Math.round(Math.min(available - minimum, Math.max(minimum, available * ratio)))
}
