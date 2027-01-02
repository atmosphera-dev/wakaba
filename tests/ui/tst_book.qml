// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 1294
    height: 794

    FakeSourceModel {
        id: source
    }
    FakeStyleModel {
        id: styles

        page: source.page
        nodeId: root.book?.pointedNode ?? 0
    }
    property var book: null
    Component {
        id: bookComponent

        Book {
            anchors.fill: parent
            sourceModel: source
            stylesModel: styles
            hasPage: true
        }
    }

    SignalSpy {
        id: pointed

        target: book
        signalName: "pointed"
    }
    SignalSpy {
        id: offered

        signalName: "pointed"
    }
    SettlingNode {
        id: settling
    }

    TestCase {
        name: "Book"
        when: windowShown

        readonly property rect heading: Qt.rect(34, 89, 586.83, 50.39)

        function only(type) {
            const found = Finder.all(book, (item) => item instanceof type)
            compare(found.length, 1)
            return found[0]
        }
        function line() {
            return Finder.all(book, (item) => item instanceof JoiningLine)[0]
        }
        // The line ends on the middle of the outline's right edge and of the
        // highlight's left edge, as they are on screen.
        function checkLine() {
            const joining = line()
            verify(joining)
            const page = only(PagePane)
            const outline = Finder.all(page, (item) => item.border?.width === 2)[0]
            const from = Finder.placeIn(outline, book)
            // A box wider than its side is cut off there.
            fuzzyCompare(joining.start.x, Math.min(from.x + from.width, page.width) - 1, 0.01)
            fuzzyCompare(joining.start.y, from.y + from.height / 2, 0.01)

            const matching = Finder.all(book, (item) => item instanceof SourceRow && item.inMatch)
            const first = Finder.placeIn(matching[0], book)
            const last = Finder.placeIn(matching[matching.length - 1], book)
            fuzzyCompare(joining.end.x, first.x + 18 + 1, 0.01)
            fuzzyCompare(joining.end.y, (first.y + last.y + last.height) / 2, 0.51)
        }

        function init() {
            root.book = createTemporaryObject(bookComponent, root)
            verify(book)
            root.width = 1294
            compare(book.ratio, 0.6)
            book.ratio = 0.51
            book.darkPage = false
            source.page = ""
            source.canUndo = false
            source.page = "volcanoes"
            book.pointedNode = 3
            book.pointedBox = heading
            book.pointedHidden = false
            waitForPolish(root.Window.window)
            mouseMove(root, 5, root.height - 2)
            tryCompare(book, "held", false)
            pointed.clear()
        }
        // The row of the source that shows this element first, in the middle of its text.
        function rowPlace(node) {
            const row = Finder.all(book, (item) => item instanceof SourceRow && item.nodeId === node)[0]
            return row.mapToItem(book, 60, row.height / 2)
        }
        function note() {
            return Finder.all(book, (item) => item instanceof HiddenNote)[0]
        }

        function test_thinBars() {
            const labels = Finder.all(book, item => item instanceof PaneLabel)
            const start = line().start.y
            const end = line().end.y
            compare(labels[0].lineColor, Theme.spinePage)
            compare(labels[1].lineColor, Theme.spineSource)
            for (const label of labels) {
                compare(label.height, only(Spine).width / 2)
                mouseMove(label, 50, 2)
                mouseMove(root, 5, root.height - 2)
                verify(!label.expanded)
                mouseMove(label, 50, 2)
                tryCompare(label, "expanded", true)
                mouseMove(label, 50, 30)
                verify(label.expanded)
                compare(line().start.y, start)
                compare(line().end.y, end)
                checkLine()
                mouseMove(root, 5, root.height - 2)
                tryCompare(label, "expanded", false)
            }
            source.canUndo = true
            waitForPolish(root.Window.window)
            compare(labels[1].height, Theme.paneLabel)
            compare(line().start.y, start)
            compare(line().end.y - end, Theme.paneLabel - Theme.spine / 2)
            checkLine()
            source.canUndo = false
            waitForPolish(root.Window.window)
            compare(line().end.y, end)
            book.hasPage = false
            for (const label of labels)
                compare(label.height, Theme.paneLabel)
        }

        function test_editHint() {
            only(Spine).forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Tab)
            compare(root.Window.activeFocusItem.Accessible.name, "Source bar")
            book.pointedNode = 0
            const hints = () => Finder.all(book, item => item instanceof UiText && item.text.includes("to edit"))
            compare(hints()[0].text, "Point at something to edit it")
            book.pointedNode = 3
            compare(hints()[0].text, "Click dotted text to edit")
            keyClick(Qt.Key_Tab)
            compare(hints().length, 0)
        }

        function test_hiddenElement() {
            verify(!note())
            book.pointedBox = Qt.rect(0, 0, 0, 0)
            book.pointedHidden = true
            verify(!line())
            verify(note())
            waitForPolish(root.Window.window)
            // In the lines that are lit, at the right.
            const lit = Finder.all(book, (item) => item instanceof SourceRow && item.inMatch)[0]
            const row = Finder.placeIn(lit, book)
            const place = Finder.placeIn(note(), book)
            fuzzyCompare(place.y + place.height / 2, row.y + row.height / 2, 1)
            compare(place.x + place.width, row.x + row.width - 18 - 8)
            book.pointedHidden = false
            verify(!note())
        }

        function test_keyboardDoesNotInheritMouseSettling() {
            const sourceView = only(SourceView)
            sourceView.hoveredNode = 4
            sourceView.pointed(4, false)
            compare(pointed.count, 1)
            compare(pointed.signalArguments[0][0], 4)
        }

        // The page tells about the mouse, the source hears of it itself.
        function test_wayToTheSource_data() {
            return [{ tag: "drawn", shown: true }, { tag: "hidden", shown: false }]
        }
        function test_wayToTheSource(data) {
            book.connectorLines = data.shown
            checkLine()
            compare(line().opacity, data.shown ? 1 : 0)
            const end = rowPlace(3)
            const from = Qt.point(500, 160)
            for (let i = 0; i <= 20; ++i) {
                const x = from.x + (end.x - from.x) * i / 20
                const y = from.y + (end.y - from.y) * i / 20
                if (x < only(PagePane).width)
                    book.movePointer(book.mapToItem(null, x, y))
                else
                    mouseMove(root, x, y)
                if (i > 1)
                    verify(book.held, "at " + x + ", " + y)
            }
            // Other lines on the way there are not meant.
            const other = rowPlace(4)
            book.movePointer(book.mapToItem(null, 600, 140))
            verify(book.held)
            compare(pointed.count, 0)
            // Resting there means its own line, and from then on the next one counts.
            tryCompare(book, "held", false)
            compare(pointed.signalArguments.pop()[0], 3)
            pointed.clear()
            mouseMove(root, other.x, other.y)
            tryVerify(() => pointed.count > 0)
            compare(pointed.signalArguments.pop()[0], 4)
        }

        function test_resetPointer() {
            book.showMatch()
            const view = only(SourceView)
            verify(view.kept)
            const end = rowPlace(3)
            for (let i = 0; i <= 3; ++i)
                book.movePointer(book.mapToItem(null, 500 + (end.x - 500) * i / 20,
                                                160 + (end.y - 160) * i / 20))
            verify(book.held)
            pointed.clear()
            book.resetPointer()
            verify(!book.held)
            verify(!view.kept)
            verify(view.passing)
            compare(pointed.count, 0)
        }

        function test_waitingLineCancelled_data() {
            return [
                { tag: "choice", reset: false },
                { tag: "tab switch", reset: true }
            ]
        }
        function test_waitingLineCancelled(data) {
            const place = rowPlace(4)
            mouseMove(root, place.x + 300, place.y, -1)
            compare(pointed.count, 0)
            if (data.reset)
                book.resetPointer()
            else
                book.forgetMovement()
            wait(2 * settling.time)
            compare(pointed.count, 0)
            // Entering another line starts a fresh offer, after either cancellation.
            const next = rowPlace(6)
            mouseMove(root, next.x + 300, next.y, -1)
            tryCompare(pointed, "count", 1)
            compare(pointed.signalArguments[0][0], 6)
        }

        function test_linesHaveToSettle() {
            const lines = [1, 4, 6].map((node) => rowPlace(node))
            // Upwards and downwards again, away from the page and the CSS part.
            tryCompare(book, "held", false)
            book.pointInSource(3, false)
            pointed.clear()
            for (const place of lines)
                mouseMove(root, place.x + 300, place.y, -1)
            compare(pointed.count, 0)
            tryVerify(() => pointed.count > 0)
            compare(pointed.signalArguments[0][0], 6)
            compare(pointed.count, 1)

            // Something is chosen before that.
            pointed.clear()
            mouseMove(root, lines[0].x + 300, lines[0].y, -1)
            book.forgetMovement()
            wait(2 * settling.time)
            compare(pointed.count, 0)

            // Nothing is pointed at: at once.
            book.pointedNode = 0
            pointed.clear()
            mouseMove(root, lines[1].x + 300, lines[1].y, -1)
            compare(pointed.count, 1)
            // With the keyboard as well.
            book.pointedNode = 4
            const view = only(SourceView)
            view.forceActiveFocus()
            pointed.clear()
            keyClick(Qt.Key_Home)
            compare(pointed.count, 1)
        }

        // Scrolling takes a line away before the mouse has stayed on it for long enough.
        // From the first movement after that, it has to stay on one like always.
        function test_scrollingBeforeALineCounts() {
            source.addLines(200)
            waitForPolish(root.Window.window)
            const lines = Finder.all(book, (item) => item instanceof RowView)[0]
            const list = lines.parent.parent
            // Added lines precede the heading, whose place RowView preserves. Start in
            // those lines so that a downward wheel can actually move the source.
            list.scrollTo(lines.rowTop(100))
            waitForPolish(root.Window.window)
            const place = list.mapToItem(root, 100, 300)
            const nodeUnderMouse = () => lines.value(lines.rowAt(list.contentY + 300), "nodeId")
            offered.target = only(SourceView)
            mouseMove(root, place.x, place.y)
            compare(pointed.count, 0)
            mouseWheel(root, place.x, place.y, 0, -120)
            wait(2 * settling.time)
            compare(pointed.count, 0)
            offered.clear()

            mouseMove(root, place.x + 1, place.y)
            // The real movement offers the row now; only Book's SettlingNode waits.
            compare(offered.count, 1)
            compare(offered.signalArguments[0][0], nodeUnderMouse())
            // Not at once.
            compare(pointed.count, 0)
            tryCompare(pointed, "count", 1)
            compare(pointed.signalArguments[0][0], nodeUnderMouse())
            wait(2 * settling.time)
            compare(pointed.count, 1)
        }

        // The hold ends when the mouse rests, but what was scrolled under it isn't meant.
        function test_scrollingInAHold() {
            source.addLines(200)
            waitForPolish(root.Window.window)
            const lines = Finder.all(book, (item) => item instanceof RowView)[0]
            const list = lines.parent.parent
            const end = rowPlace(3)
            const start = Qt.point(500, 160)
            const toward = Qt.point(start.x + (end.x - start.x) * 0.4,
                                    start.y + (end.y - start.y) * 0.4)
            book.movePointer(book.mapToItem(null, start))
            wait(20)
            book.movePointer(book.mapToItem(null, toward))
            verify(book.held, "source " + only(SourceView).matchBox + "; end " + end
                   + "; joining line " + line())
            mouseMove(root, end.x, end.y)
            verify(book.held)
            const before = list.contentY
            // At the heading the source is at its bottom after rows were added above it.
            mouseWheel(root, end.x, end.y, 0, 120)
            mouseWheel(root, end.x, end.y, 0, 120)
            tryCompare(book, "held", false)
            tryCompare(list, "contentY", before - 96)
            wait(2 * settling.time)
            compare(pointed.count, 0)
            mouseMove(root, end.x + 1, end.y)
            tryCompare(pointed, "count", 1)
            const y = root.mapToItem(list, 0, end.y).y
            compare(pointed.signalArguments[0][0], lines.value(lines.rowAt(list.contentY + y), "nodeId"))
        }

        function test_sides() {
            compare(only(PagePane).width, 655)
            compare(only(SourcePane).x, 665)
            compare(only(SourcePane).width, 629)
            // Labels of both sides are level.
            const labels = Finder.all(book, (item) => item instanceof PaneLabel)
            compare(labels.length, 2)
            compare(labels[0].height, labels[1].height)
            compare(Finder.placeIn(labels[0], book).y, Finder.placeIn(labels[1], book).y)
        }

        function test_lineEnds() {
            checkLine()
            book.pointedNode = 4
            book.pointedBox = Qt.rect(34, 159.39, 586.83, 54)
            waitForPolish(root.Window.window)
            checkLine()
        }

        function test_lineFollowsThePage() {
            const start = line().start.y
            book.pointedBox = Qt.rect(34, 89, 586.83, 159.59)
            verify(line().start.y > start + 50)
            checkLine()
            book.pointedBox = Qt.rect(34, 20, 200, 50)
            checkLine()
        }

        function test_lineFollowsTheSource() {
            book.pointedNode = 6
            waitForPolish(root.Window.window)
            const end = line().end.y
            source.toggleFold(5)
            tryVerify(() => line().end.y > end + 60)
            waitForPolish(root.Window.window)
            checkLine()
        }

        function test_lineNeedsBothEnds() {
            verify(line())
            book.pointedBox = Qt.rect(0, 0, 0, 0)
            verify(!line())
            book.pointedBox = Qt.rect(34, -200, 500, 50)
            verify(!line())
            book.pointedBox = heading
            verify(line())
            book.pointedNode = 999
            verify(!line())
        }

        function test_lineOfABoxThatIsPartlyVisible() {
            book.pointedBox = Qt.rect(34, -100, 500, 150)
            // Between the top of the page, under its label, and the outline's bottom.
            compare(line().start.y, Theme.spine / 2 + (50 + 9) / 2)
            book.ownPage = true
            compare(line().start.y, Theme.paneLabel + (50 + 9) / 2)
        }

        function test_draggingTheFold() {
            const spine = only(Spine)
            mousePress(spine, 5, 300)
            for (const x of [-20, -60, -45])
                mouseMove(spine, x, 300)
            mouseRelease(spine, 5, 300)
            waitForPolish(root.Window.window)
            verify(book.ratio < 0.5)
            compare(only(PagePane).width + spine.width + only(SourcePane).width, book.width)
            compare(only(PagePane).x + only(PagePane).width, spine.x)
            checkLine()
        }

        function tags() {
            return Finder.all(book, (item) => item.objectName === "sourceTags")[0]
        }
        // At the least width the tags are there, and the element's one is lit.
        function test_onlyTags() {
            const spine = only(Spine)
            book.setPageWidth(5000)
            waitForPolish(root.Window.window)
            compare(only(SourcePane).width, 129)
            verify(tags())
            verify(!Finder.all(book, (item) => item instanceof StylesView)[0])
            const rows = Finder.all(tags(), (item) => item.tag !== undefined)
            compare(rows.map((row) => row.tag), ["<article>", "<header>", "<h1>", "<p>", "<h2>", "<p>"])
            compare(rows.filter((row) => row.isMatch).map((row) => row.tag), ["<h1>"])
            verify(line())
            const place = Finder.placeIn(rows[2], book)
            fuzzyCompare(line().end.x, place.x + 1, 0.01)
            fuzzyCompare(line().end.y, place.y + place.height / 2, 0.51)
            // Tags point, too.
            mouseMove(rows[4], 20, 10)
            tryVerify(() => pointed.count > 0)
            compare(pointed.signalArguments[pointed.count - 1][0], rows[4].nodeId)

            const widen = Finder.all(book, (item) => item.Accessible.name === "Widen")[0]
            mouseClick(widen)
            waitForPolish(root.Window.window)
            compare(book.ratio, 0.6)
            verify(!tags())
            verify(spine.activeFocus)
            checkLine()
        }

        function test_backToTheStart_data() {
            return [{ tag: "double click", go: (spine) => mouseDoubleClickSequence(spine, 5, 300) },
                    { tag: "Home", go: () => keyClick(Qt.Key_Home) },
                    { tag: "Enter", go: () => keyClick(Qt.Key_Return) }]
        }
        function test_backToTheStart(data) {
            const spine = only(Spine)
            spine.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Left)
            verify(book.ratio < 0.51)
            waitForPolish(root.Window.window)
            data.go(spine)
            compare(book.ratio, 0.6)
        }

        function test_foldFollowsThePointer() {
            const spine = only(Spine)
            const start = spine.x
            mousePress(spine, 5, 300)
            mouseMove(root, start + 5 - 100, 300)
            waitForPolish(root.Window.window)
            compare(spine.x, start - 100)
            mouseMove(root, start + 5 + 60, 300)
            waitForPolish(root.Window.window)
            compare(spine.x, start + 60)
            mouseMove(root, 3, 300)
            waitForPolish(root.Window.window)
            compare(spine.x, Theme.paneMinimum)
            // The source gets less, but never nothing.
            mouseMove(root, root.width + 50, 300)
            waitForPolish(root.Window.window)
            compare(only(SourcePane).width, 129)
            mouseMove(root, start + 5, 300)
            waitForPolish(root.Window.window)
            compare(spine.x, start)
            mouseRelease(root, start + 5, 300)
        }

        // Several moves can come before the fold has followed the first.
        function test_fastMoves() {
            const spine = only(Spine)
            const start = spine.x
            mousePress(spine, 5, 300)
            for (const x of [-10, -20, -30, -40])
                mouseMove(root, start + 5 + x, 300, -1)
            mouseRelease(root, start + 5 - 40, 300)
            tryCompare(spine, "x", start - 40)
        }

        function test_foldWithKeyboard() {
            const spine = only(Spine)
            const start = spine.x
            spine.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Left)
            tryCompare(spine, "x", start - 16)
            keyClick(Qt.Key_Right)
            keyClick(Qt.Key_Right)
            tryCompare(spine, "x", start + 16)
            checkLine()
        }

        function test_resizingTheWindow() {
            root.width = 900
            waitForPolish(root.Window.window)
            compare(only(PagePane).width, Math.round(890 * 0.51))
            checkLine()
        }

        function test_darkPage() {
            compare(line().startColor, Theme.outline)
            book.darkPage = true
            compare(line().startColor, Theme.outlineOnDark)
            compare(line().rimColor, Theme.outlineOnDark)
            compare(line().color, Theme.outline)
        }
    }
}
