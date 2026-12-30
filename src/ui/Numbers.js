// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

// The smallest value that makes sense for a style property.
function minimumFor(property) {
    if (property === "font-size")
        return 1
    // Of a property that somebody added it isn't known. The page takes only what makes sense.
    return ["padding", "border-radius", "width"].includes(property) ? 0 : -Infinity
}

// The value after dragging by a distance: whole numbers, one per pixel.
function dragged(start, distance, minimum) {
    return Math.max(minimum, Math.round(start + distance))
}

// A number as written in CSS, with at most two decimals.
function written(number) {
    return String(Math.round(number * 100) / 100)
}

// A file size for people, in steps of a thousand: 640 bytes, 2 MB, 1.4 GB.
function sizeText(bytes) {
    if (bytes < 1000)
        return bytes + (bytes === 1 ? " byte" : " bytes")
    const units = ["kB", "MB", "GB", "TB"]
    let amount = bytes
    let unit = -1
    // Not 1000 kB but 1 MB, so what is rounded up counts too.
    while (unit < units.length - 1 && Math.round(amount) >= 1000) {
        amount /= 1000
        ++unit
    }
    return (amount < 10 ? Math.round(amount * 10) / 10 : Math.round(amount)) + " " + units[unit]
}
