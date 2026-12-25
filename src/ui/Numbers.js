// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

// The smallest value that makes sense for a style property.
function minimumFor(property) {
    if (property === "font-size")
        return 1
    return property.startsWith("margin") ? -Infinity : 0
}

// The value after dragging by a distance: whole numbers, one per pixel.
function dragged(start, distance, minimum) {
    return Math.max(minimum, Math.round(start + distance))
}

// A number as written in CSS, with at most two decimals.
function written(number) {
    return String(Math.round(number * 100) / 100)
}
