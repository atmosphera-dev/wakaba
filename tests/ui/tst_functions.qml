// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest

import "qrc:/qt/qml/Wakaba/Ui/Colors.js" as Colors
import "qrc:/qt/qml/Wakaba/Ui/Fields.js" as Fields
import "qrc:/qt/qml/Wakaba/Ui/Geometry.js" as Geometry
import "qrc:/qt/qml/Wakaba/Ui/Numbers.js" as Numbers
import "qrc:/qt/qml/Wakaba/Ui/SourceMarkup.js" as SourceMarkup

TestCase {
    name: "Functions"

    function test_outlineAround() {
        compare(Geometry.outlineAround(Qt.rect(34, 89, 586.83, 50.39), 9),
                Qt.rect(25, 80, 605, 68))
        compare(Geometry.outlineAround(Qt.rect(10, 10, 0, 5), 9), Qt.rect(0, 0, 0, 0))
    }

    // Neither Undo nor Redo brings back what was there.
    function test_replaceText_data() {
        return [
            { tag: "something else", left: "lava", words: "moon" },
            { tag: "nothing", left: "lava", words: "" },
            { tag: "the same", left: "lava", words: "lava" },
            { tag: "typed and deleted", left: "", words: "" },
            { tag: "taken back", left: "lava", words: "", undone: true },
            { tag: "read only", left: "", words: "", readOnly: true },
        ]
    }
    function test_replaceText(data) {
        const field = createTemporaryQmlObject("import QtQuick; TextInput {}", this)
        field.insert(0, "volcano")
        field.remove(0, 7)
        field.insert(0, data.left)
        if (data.undone)
            field.undo()
        else
            compare(field.text, data.left)
        verify(field.canUndo || field.canRedo)
        field.readOnly = data.readOnly ?? false
        Fields.replaceText(field, data.words)
        field.readOnly = false
        compare(field.text, data.words)
        verify(!field.canUndo && !field.canRedo)
    }

    function test_placed() {
        const item = { x: 100, y: 20 }
        compare(Geometry.placed(Qt.rect(1, 2, 30, 40), item), Qt.rect(101, 22, 30, 40))
        compare(Geometry.placed(Qt.rect(0, 0, 0, 0), item), Qt.rect(0, 0, 0, 0))
    }

    function test_notePlace() {
        const size = Qt.size(200, 24)
        const lines = Qt.rect(100, 300, 600, 32)
        // After the text, in the middle of the first row.
        compare(Geometry.notePlace(lines, 400, 32, size, 800), Qt.point(492, 304))
        compare(Geometry.notePlace(Qt.rect(100, 300, 600, 320), 484, 32, size, 800),
                Qt.point(492, 304))
        // Without room there, under the lines.
        compare(Geometry.notePlace(lines, 485, 32, size, 800), Qt.point(492, 334))
        // At the bottom of what is shown, over them.
        compare(Geometry.notePlace(lines, 700, 32, size, 340), Qt.point(492, 314))
    }

    function test_visiblePart_data() {
        return [
            { tag: "inside", box: Qt.rect(10, 20, 30, 40), part: Qt.rect(10, 20, 30, 40) },
            { tag: "over all edges", box: Qt.rect(-5, -5, 500, 500), part: Qt.rect(0, 0, 100, 80) },
            { tag: "below", box: Qt.rect(10, 80, 30, 40), part: Qt.rect(0, 0, 0, 0) },
            { tag: "above", box: Qt.rect(10, -40, 30, 40), part: Qt.rect(0, 0, 0, 0) },
            { tag: "beside", box: Qt.rect(100, 0, 30, 40), part: Qt.rect(0, 0, 0, 0) }
        ]
    }
    function test_visiblePart(data) {
        compare(Geometry.visiblePart(data.box, 100, 80), data.part)
    }

    function test_pageWidth_data() {
        return [
            { tag: "ratio", available: 1284, ratio: 0.51, width: 655 },
            { tag: "page at its minimum", available: 1000, ratio: 0.01, width: 220 },
            { tag: "source at its minimum", available: 1000, ratio: 0.99, width: 900 },
            { tag: "source at an uneven minimum", available: 1285, ratio: 0.99, width: 1156 },
            { tag: "no room for both", available: 230, ratio: 0.9, width: 115 }
        ]
    }
    function test_pageWidth(data) {
        compare(Geometry.pageWidth(data.available, data.ratio, 220, 0.1), data.width)
    }

    function test_spreadWidth_data() {
        return [
            { tag: "ratio", available: 1000, ratio: 0.51, left: 300, right: 250, expected: 510 },
            { tag: "left minimum", available: 800, ratio: 0, left: 350, right: 200, expected: 350 },
            { tag: "right minimum", available: 800, ratio: 1, left: 200, right: 350, expected: 450 },
            { tag: "intrinsic width", available: 650, ratio: 0.8, left: 350, right: 300, expected: 350 }
        ]
    }
    function test_spreadWidth(data) {
        compare(Geometry.spreadWidth(data.available, data.ratio, data.left, data.right),
                data.expected)
    }
    function test_columnTop_data() {
        return [
            { tag: "normal", available: 800, content: 200, centered: false, expected: 18 },
            { tag: "centered", available: 800, content: 200, centered: true, expected: 300 },
            { tag: "overflow", available: 200, content: 400, centered: true, expected: 18 },
            { tag: "margin", available: 200, content: 180, centered: true, expected: 18 }
        ]
    }
    function test_columnTop(data) {
        compare(Geometry.columnTop(data.available, data.content, 18, data.centered), data.expected)
    }

    function test_leafMinimum() {
        compare(Geometry.leafMinimum(100), 136)
        compare(Geometry.leafMinimum(412), 448)
        compare(Geometry.leafMinimum(420), 488)
        compare(Geometry.leafMinimum(444), 512)
        // The content also fits when the leaf gets wider and its margins larger.
        for (let content = 380; content < 480; ++content)
            for (let width = Geometry.leafMinimum(content); width < 600; ++width)
                verify(width - 2 * Geometry.leafMargin(width) >= content,
                       content + " in " + width)
    }
    function test_united() {
        compare(Geometry.united(Qt.rect(10, 20, 40, 30), Qt.rect(70, 80, 20, 10)),
                Qt.rect(10, 20, 80, 70))
        compare(Geometry.united(Qt.rect(10, 20, 40, 30), Qt.rect(-10, -20, 5, 5)),
                Qt.rect(-10, -20, 60, 70))
    }
    function test_focusRectangle() {
        const page = { x: 1000, y: 1000, parent: null }
        const item = { x: 3, y: 4, width: 30, height: 40, parent: { x: 7, y: 16, parent: page } }
        compare(Geometry.focusRectangle(item, page), Qt.rect(10, 20, 30, 40))
        item.revealRectangle = Qt.rect(-5, -6, 100, 80)
        compare(Geometry.focusRectangle(item, page), Qt.rect(5, 14, 100, 80))
        item.revealAtStart = true
        compare(Geometry.focusRectangle(item, page), Qt.rect(0, 0, 0, 0))
    }
    function test_placeIn() {
        const page = { x: 1000, y: 1000, parent: null }
        const item = { x: 3, y: 4, parent: { x: 7, y: 16, parent: page } }
        compare(Geometry.placeIn(item, page, Qt.rect(1, 2, 30, 40)), Qt.rect(11, 22, 30, 40))
        compare(Geometry.placeIn(page, page, Qt.rect(1, 2, 30, 40)), Qt.rect(1, 2, 30, 40))
    }

    function test_tabWidth_data() {
        return [
            { tag: "none", available: 500, count: 0, width: 184 },
            { tag: "plenty of room", available: 2000, count: 4, width: 184 },
            { tag: "shared", available: 652, count: 4, width: 160 },
            { tag: "too many", available: 400, count: 9, width: 144 }
        ]
    }
    function test_tabWidth(data) {
        compare(Geometry.tabWidth(data.available, data.count, 4, 144, 184), data.width)
    }

    function test_rowLength() {
        compare(Geometry.rowLength(0, 100, 4), 0)
        compare(Geometry.rowLength(1, 100, 4), 100)
        compare(Geometry.rowLength(3, 100, 4), 308)
    }

    function test_scrolledToShow_data() {
        return [
            { tag: "already shown", offset: 50, start: 60, length: 20, to: 50 },
            { tag: "before", offset: 50, start: 10, length: 20, to: 10 },
            { tag: "after", offset: 50, start: 200, length: 20, to: 120 },
            { tag: "partly after", offset: 50, start: 140, length: 20, to: 60 },
            { tag: "too long", offset: 50, start: 70, length: 300, to: 70 },
            // Nothing of a line is cut off.
            { tag: "between pixels, before", offset: 50, start: 10.7, length: 20, to: 10 },
            { tag: "between pixels, after", offset: 50, start: 140.3, length: 20.1, to: 61 }
        ]
    }
    function test_scrolledToShow(data) {
        compare(Geometry.scrolledToShow(data.offset, 100, data.start, data.length), data.to)
    }

    function test_scrolledToShowWithoutViewport_data() {
        return [
            { tag: "zero at start", shown: 0, offset: 0, start: 200 },
            { tag: "zero already scrolled", shown: 0, offset: 50, start: 10 },
            { tag: "negative at start", shown: -10, offset: 0, start: 200 },
            { tag: "negative already scrolled", shown: -10, offset: 50, start: 10 }
        ]
    }
    function test_scrolledToShowWithoutViewport(data) {
        compare(Geometry.scrolledToShow(data.offset, data.shown, data.start, 20), data.offset)
    }

    function test_scrolledToRead_data() {
        return [
            // 100 are shown, from 200 on; the content reaches from -10 to 1000.
            { tag: "in view", start: 250, length: 50, expected: 200 },
            { tag: "long, starts high", start: 220, length: 500, expected: 200 },
            { tag: "long, starts low", start: 290, length: 500, expected: 265 },
            { tag: "endless", start: 600, length: Infinity, expected: 575 },
            { tag: "end out of view", start: 270, length: 40, expected: 245 },
            { tag: "just fits", start: 270, length: 90, expected: 260 },
            { tag: "above", start: 100, length: 20, expected: 75 },
            { tag: "below", start: 500, length: 20, expected: 475 },
            { tag: "at the very start", start: 0, length: 20, expected: -10 },
            { tag: "at the very end", start: 980, length: 20, expected: 900 }
        ]
    }
    function test_scrolledToRead(data) {
        const read = (offset) => Geometry.scrolledToRead(offset, 100, data.start, data.length,
                                                         -10, 1000)
        compare(read(200), data.expected)
        // Once it is in view, it stays.
        compare(read(data.expected), data.expected)
    }

    function test_rowAt() {
        compare(Geometry.rowAt(5, 5, 0.25), { row: 5, part: 0.25 })
        compare(Geometry.rowAt(10, 13, 0.5), { row: 12, part: 0 })
        compare(Geometry.rowAt(10, 13, 1), { row: 13, part: 1 })
    }

    function test_centered() {
        compare(Geometry.centered(500, 200, 0, 1000), 400)
        compare(Geometry.centered(50, 200, 0, 1000), 0)
        compare(Geometry.centered(980, 200, 0, 1000), 800)
        compare(Geometry.centered(80, 200, -14, 100), -14)
    }

    function test_rowForDrag_data() {
        // Middles at 50, 204 and 358.
        return [
            { tag: "stays", pointer: 60, from: 0, to: 0 },
            { tag: "not far enough", pointer: 200, from: 0, to: 0 },
            { tag: "past the next", pointer: 210, from: 0, to: 1 },
            { tag: "past two", pointer: 400, from: 0, to: 2 },
            { tag: "past the end", pointer: 9000, from: 1, to: 2 },
            { tag: "back", pointer: 190, from: 2, to: 1 },
            { tag: "before the start", pointer: -20, from: 2, to: 0 }
        ]
    }
    function test_rowForDrag(data) {
        compare(Geometry.rowForDrag(data.pointer, data.from, [100, 200, 100], 4), data.to)
    }
    // A thing that has changed places must not go back at once.
    function test_rowForDragSettles() {
        compare(Geometry.rowForDrag(160, 0, [50, 200], 4), 1)
        compare(Geometry.rowForDrag(160, 1, [200, 50], 4), 1)
    }

    function test_sharedGap() {
        compare(Geometry.sharedGap(100, 0, 4, 14), 4)
        compare(Geometry.sharedGap(55, 5, 4, 14), 11)
        compare(Geometry.sharedGap(200, 2, 4, 14), 14)
        compare(Geometry.sharedGap(-30, 4, 4, 14), 4)
    }

    function test_bookSides_data() {
        return [
            { tag: "wide", oneSide: false, closed: false, turned: false, page: true, source: true },
            { tag: "wide, closed", oneSide: false, closed: true, turned: false, page: true, source: false },
            { tag: "one side", oneSide: true, closed: false, turned: false, page: true, source: false },
            { tag: "one side, turned", oneSide: true, closed: false, turned: true, page: false, source: true },
            { tag: "one side, closed", oneSide: true, closed: true, turned: false, page: true, source: false }
        ]
    }
    function test_bookSides(data) {
        const sides = Geometry.bookSides(data.oneSide, data.closed, data.turned)
        compare([sides.page, sides.source], [data.page, data.source])
    }

    function test_colors() {
        const color = Qt.color("#80ac3653")
        compare([0, 1, 2].map((channel) => Colors.channelOf(color, channel)), [172, 54, 83])
        // Every value comes back, and the rest stays.
        for (const value of [0, 1, 83, 127, 128, 254, 255]) {
            const changed = Colors.withChannel(color, 1, value)
            compare([0, 1, 2].map((channel) => Colors.channelOf(changed, channel)),
                    [172, value, 83])
            compare(changed.a, color.a)
        }
        compare([0, 9, 172, 255].map(Colors.hexPair), ["00", "09", "AC", "FF"])
    }

    function test_sizeText() {
        compare([0, 1, 999, 1000, 1540, 2000000, 12600000, 999600, 1400000000].map(Numbers.sizeText),
                ["0 bytes", "1 byte", "999 bytes", "1 kB", "1.5 kB", "2 MB", "13 MB", "1 MB", "1.4 GB"])
    }

    function test_escaped_data() {
        return [
            { tag: "markup", text: "<b a=\"1\">&amp;", markup: "&lt;b a=&quot;1&quot;&gt;&amp;amp;" },
            { tag: "spaces", text: "a  b   c", markup: "a&nbsp; b&nbsp;&nbsp; c" },
            { tag: "tab", text: "\ta", markup: "&nbsp;&nbsp;&nbsp; a" },
            { tag: "lines", text: "a\nb\r\nc", markup: "a<br>b<br>c" }
        ]
    }
    function test_escaped(data) {
        compare(SourceMarkup.escaped(data.text), data.markup)
    }

    function test_spanMarkup() {
        const colors = { tag: "#111111", attribute: "#222222" }
        compare(SourceMarkup.spanMarkup({ kind: "tag", text: "<p>" }, colors),
                "<b><font color=\"#111111\">&lt;p&gt;</font></b>")
        compare(SourceMarkup.spanMarkup({ kind: "attribute", text: " a" }, colors),
                "<b><font color=\"#222222\"> a</font></b>")
        compare(SourceMarkup.spanMarkup({ kind: "text", text: "a<b" }, colors), "a&lt;b")
        compare(SourceMarkup.spanMarkup({ kind: "fold", text: "..." }, colors),
                "<a href=\"fold\">...</a>")
    }

    function test_lines() {
        const spans = [{ kind: "tag", text: "<p>" }, { kind: "text", text: "a" }]
        compare(SourceMarkup.lineMarkup(spans, { tag: "#111111" }),
                "<b><font color=\"#111111\">&lt;p&gt;</font></b>a")
        compare(SourceMarkup.plainText(spans), "<p>a")
        verify(!SourceMarkup.isFoldOnly(spans))
        verify(!SourceMarkup.isFoldOnly([]))
        verify(!SourceMarkup.isFoldOnly([{ kind: "fold", text: "a" }, { kind: "tag", text: ">" }]))
        verify(SourceMarkup.isFoldOnly([{ kind: "fold", text: "a" }]))
    }

    function test_numbers() {
        compare(Numbers.minimumFor("font-size"), 1)
        compare(Numbers.minimumFor("padding"), 0)
        compare(Numbers.minimumFor("margin"), -Infinity)
        compare(Numbers.dragged(48, 27.6, 1), 76)
        compare(Numbers.dragged(48, -100, 1), 1)
        compare(Numbers.dragged(16.5, 1, 1), 18)
        compare(Numbers.written(48), "48")
        compare(Numbers.written(13.3333), "13.33")
    }
}
