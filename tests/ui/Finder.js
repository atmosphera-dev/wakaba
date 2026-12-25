// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

// All visible items under root, root included, for which matches(item) is true.
function all(root, matches) {
    const found = matches(root) ? [root] : []
    for (const child of root.children) {
        if (child.visible)
            found.push(...all(child, matches))
    }
    return found
}

// The rectangle of an item in the coordinates of another.
function placeIn(item, other) {
    return item.mapToItem(other, 0, 0, item.width, item.height)
}

function centerX(item, other) {
    const place = placeIn(item, other)
    return place.x + place.width / 2
}

function centerY(item, other) {
    const place = placeIn(item, other)
    return place.y + place.height / 2
}
