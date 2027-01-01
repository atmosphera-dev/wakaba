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

// A box in the coordinates of the item around this one. No box stays none.
function placed(box, item) {
    if (box.width <= 0 || box.height <= 0)
        return Qt.rect(0, 0, 0, 0)
    return Qt.rect(item.x + box.x, item.y + box.y, box.width, box.height)
}

// Where a note about highlighted lines goes: to the end of their first row, if there is
// room after its text. Otherwise right under the lines, or over them where nothing is
// shown further down.
function notePlace(lines, textEnd, row, size, bottom) {
    const gap = 8
    const right = lines.x + lines.width - gap
    if (right - size.width >= textEnd + gap)
        return Qt.point(right - size.width, lines.y + (Math.min(row, lines.height) - size.height) / 2)
    const under = lines.y + lines.height + 2
    return Qt.point(right - size.width, Math.min(under, bottom - size.height - 2))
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

// Where a thing in a row belongs while it is dragged along: past every neighbor whose
// middle the pointer has passed. The lengths are those of all things, in their order.
function rowForDrag(pointer, from, lengths, gap) {
    let start = 0
    let to = from
    for (let row = 0; row < lengths.length; ++row) {
        const middle = start + lengths[row] / 2
        if (row < from && pointer < middle)
            return row
        if (row > from && pointer > middle)
            to = row
        start += lengths[row] + gap
    }
    return to
}

// The gap between things that share the room left over, between least and most.
function sharedGap(room, count, least, most) {
    if (count === 0)
        return least
    return Math.max(least, Math.min(most, Math.floor(room / count)))
}

// Where to scroll from offset so that a part of the content is in the shown length,
// moving as little as possible. Of a part that is too long the start is shown. It is a whole
// number, and cuts off nothing of a part that isn't on whole pixels.
function scrolledToShow(offset, shown, start, length) {
    // There is no viewport to reveal anything in before layout gives it room.
    if (shown <= 0)
        return offset
    if (start < offset || length > shown)
        return Math.floor(start)
    return Math.max(offset, Math.ceil(start + length - shown))
}

// Where to scroll from offset so that something long can be read: all of it if it fits,
// otherwise from a quarter down. What is well in view already stays where it is. The
// content reaches from first to last.
function scrolledToRead(offset, shown, start, length, first, last) {
    const quarter = shown / 4
    const fits = length <= shown
    const startsInView = start >= offset && start <= offset + shown
    if (startsInView && (fits ? start + length <= offset + shown : start <= offset + quarter))
        return offset
    const above = fits ? Math.min(quarter, shown - length) : quarter
    return Math.max(first, Math.min(last - shown, start - above))
}

// The row that is this part, from 0 to 1, of the way through the rows from first to
// last, and which part of that row it is.
function rowAt(first, last, part) {
    const place = first + part * (last - first + 1)
    const row = Math.min(last, Math.floor(place))
    return { row: row, part: place - row }
}

// Where to scroll so that a place is in the middle of the shown length, without
// going past the start or the end.
function centered(place, shown, start, end) {
    return Math.max(start, Math.min(end - shown, place - shown / 2))
}

// Which sides of the book are shown. Where there is only room for one, it is the page,
// or the source when it is turned over to that. Otherwise it is both, unless the
// source was closed.
function bookSides(oneSide, closed, turned) {
    if (oneSide)
        return { page: !turned, source: turned }
    return { page: true, source: !closed }
}

// How wide the page side is. The page keeps its minimum and the source its share of the whole;
// without room for both they get half each.
function pageWidth(available, ratio, minimum, sourceShare) {
    if (available <= minimum + available * sourceShare)
        return Math.round(available / 2)
    const most = available - Math.ceil(available * sourceShare)
    return Math.round(Math.min(most, Math.max(minimum, available * ratio)))
}

// A spread can have different intrinsic requirements on its two leaves.
function spreadWidth(available, ratio, leftMinimum, rightMinimum) {
    return Math.round(Math.max(leftMinimum,
                               Math.min(available - rightMinimum, available * ratio)))
}

// Keep fitting forms centered, and start overflowing ones at their usual margin.
function columnTop(available, content, margin, centered) {
    return centered ? Math.max(margin, Math.round((available - content) / 2)) : margin
}

// How wide a leaf has to be, so that its content fits then and also in every wider leaf,
// where the margins may be larger.
function leafMinimum(content) {
    const wide = content + 2 * leafMargin(wideLeaf)
    return wide <= wideLeaf ? content + 2 * leafMargin(0) : wide
}

// Scroll owners use the control's public reveal rectangle, if it supplies one.
function focusRectangle(item, other) {
    // Initial focus can mark a choice while the reader starts at the heading.
    if (item.revealAtStart)
        return Qt.rect(0, 0, 0, 0)
    const box = item.revealRectangle ?? Qt.rect(0, 0, item.width, item.height)
    return placeIn(item, other, box)
}

// A box of an item, in the coordinates of one around it. Unlike with mapToItem, a binding
// follows it when anything on the way is moved.
function placeIn(item, other, box) {
    let x = box.x
    let y = box.y
    for (let place = item; place && place !== other; place = place.parent) {
        x += place.x
        y += place.y
    }
    return Qt.rect(x, y, box.width, box.height)
}

function united(first, second) {
    const left = Math.min(first.x, second.x)
    const top = Math.min(first.y, second.y)
    return Qt.rect(left, top, Math.max(first.x + first.width, second.x + second.width) - left,
                   Math.max(first.y + first.height, second.y + second.height) - top)
}

// From here on, a leaf has the larger margins.
const wideLeaf = 480

// The margin at both sides of a leaf: less when there is little room.
function leafMargin(width) {
    return width < wideLeaf ? 18 : 34
}

// Whether an item is another one or somewhere in it.
function isInside(item, other) {
    for (let place = item; place; place = place.parent) {
        if (place === other)
            return true
    }
    return false
}
