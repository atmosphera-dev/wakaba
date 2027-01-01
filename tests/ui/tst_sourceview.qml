// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 620
    height: 500

    FakeSourceModel {
        id: source
    }
    SourceView {
        id: view

        width: parent.width
        height: parent.height
        model: source
    }
    SignalSpy {
        id: pointed

        target: view
        signalName: "pointed"
    }

    SignalSpy {
        id: chosen

        target: view
        signalName: "chosen"
    }
    SignalSpy {
        id: touched

        target: view
        signalName: "touched"
    }

    TestCase {
        name: "SourceView"
        when: windowShown

        function rows() {
            return Finder.all(view, (item) => item instanceof SourceRow && item.inUse)
                         .sort((a, b) => a.index - b.index)
        }
        function row(index) {
            const found = rows().find((item) => item.index === index)
            verify(found, "row " + index)
            return found
        }
        function list() {
            return Finder.all(view, (item) => item instanceof Flickable)[0]
        }
        function lines() {
            return Finder.all(view, (item) => item instanceof RowView)[0]
        }
        // Where a line is in the view, whether it can be seen or not.
        function placeOf(index) {
            return lines().rowTop(index) - list().contentY
        }
        function foldButton(index) {
            return Finder.all(row(index), (item) => item instanceof FlatButton)[0]
        }

        function init() {
            view.pointedNode = 0
            view.release()
            source.page = ""
            source.page = "volcanoes"
            view.width = Qt.binding(() => root.width)
            view.height = Qt.binding(() => root.height)
            waitForPolish(root.Window.window)
            mouseMove(root, 5, root.height - 2)
            pointed.clear()
            chosen.clear()
            touched.clear()
        }

        function test_lines() {
            compare(rows().length, 8)
            compare(row(2).Accessible.name, "<h1>How volcanoes form</h1>")
            compare(row(4).Accessible.name, "+ Show <svg> picture code")
            // Indented lines start further to the right.
            const code = (index) => Finder.all(row(index), (item) => item instanceof CodeText)[0]
            compare(code(1).x - code(0).x, 18)
        }

        function test_choosing() {
            mouseClick(row(2), 60, 10)
            compare(chosen.count, 1)
            compare(chosen.signalArguments[0][0], row(2).nodeId)
            // A fold opens instead.
            mouseClick(foldButton(4))
            compare(chosen.count, 1)

            view.forceActiveFocus()
            keyClick(Qt.Key_Home)
            keyClick(Qt.Key_Return)
            compare(chosen.count, 2)
            compare(chosen.signalArguments[1][0], row(0).nodeId)
        }

        // Straight from elsewhere onto a line, which hears of it before the view does.
        function test_comingIn() {
            view.height = 200
            waitForPolish(root.Window.window)
            mouseMove(root, 60, 400)
            pointed.clear()
            const node = row(2).nodeId
            mouseMove(row(2), 60, 10)
            verify(pointed.count > 0)
            compare(pointed.signalArguments[0][0], node)
        }

        function test_heldAndKept() {
            view.held = true
            mouseMove(row(2), 60, 10)
            compare(pointed.count, 0)
            // Released, the line under the mouse counts at once.
            const node = row(2).nodeId
            view.held = false
            compare(pointed.count, 1)
            compare(pointed.signalArguments[0][0], node)

            mouseClick(row(2), 60, 10)
            pointed.clear()
            mouseMove(row(3), 60, 10)
            compare(pointed.count, 0)
            view.release()
            mouseMove(row(5), 60, 10)
            compare(pointed.count, 1)
        }

        // The CSS part opens below and takes room away.
        // Asked for from somewhere else, so the mouse isn't here yet.
        function test_showMatch() {
            view.height = 120
            view.pointedNode = 4
            const first = source.firstRow(4)
            view.showMatch()
            waitForPolish(root.Window.window)
            verify(view.matchBox.height > 0)
            // On its way in it crosses other lines.
            pointed.clear()
            mouseMove(view, 100, 20)
            mouseMove(view, 100, 60)
            compare(pointed.count, 0)
            // The keyboard goes on from there.
            view.forceActiveFocus()
            keyClick(Qt.Key_Up)
            compare(pointed.signalArguments[0][0], source.data(source.index(first - 1, 0), Qt.UserRole + 1))
            view.release()
            mouseMove(view, 100, 30)
            verify(pointed.count > 1)
        }

        function test_lessRoom() {
            const node = row(5).nodeId
            view.pointedNode = node
            const line = row(5)
            mouseMove(line, 60, 10)
            pointed.clear()
            view.height = placeOf(5) + 5
            tryVerify(() => view.matchBox.height > 0)
            verify(placeOf(5) >= -0.5)
            verify(placeOf(5) + line.height <= view.height + 0.5)
            verify(view.matchBox.y + view.matchBox.height <= view.height)
            wait(50)
            compare(pointed.count, 0)

            // What was out of view before is not brought back.
            view.height = Qt.binding(() => root.height)
            view.height = 60
            list().scrollTo(-Infinity)
            const offset = list().contentY
            view.height = 50
            compare(list().contentY, offset)
        }

        // The same for an element that goes on far below.
        function test_lessRoomForALongElement() {
            for (let i = 0; i < 60; ++i)
                source.addLine(77, 0, [{ kind: "text", text: "Line " + i }])
            const start = source.firstRow(77)
            view.pointedNode = 77
            tryVerify(() => view.matchBox.height > 100)
            view.height = placeOf(start) + 10
            verify(view.matchBox.height > 0)
            compare(view.matchBox.y + view.matchBox.height, view.height)
        }

        function test_longElementComesUpToBeRead() {
            source.addLines(200)
            for (let i = 0; i < 60; ++i)
                source.addLine(77, 0, [{ kind: "text", text: "Line " + i }])
            const top = () => placeOf(source.firstRow(view.pointedNode))
            view.pointedNode = 77
            view.revealMatch()
            fuzzyCompare(top(), view.height / 4, 1)
            fuzzyCompare(view.matchBox.height, view.height * 3 / 4, 2)
            const offset = list().contentY
            view.revealMatch()
            compare(list().contentY, offset)

            // The CSS part takes room away; the mouse is not here.
            view.height = 280
            mouseMove(root, 300, 400)
            view.height = 240
            fuzzyCompare(top(), 240 / 4, 1)
            compare(view.matchBox.y + view.matchBox.height, view.height)

            // One line moves as little as possible.
            view.pointedNode = 150
            view.revealMatch()
            fuzzyCompare(view.matchBox.y, 0, 1)
        }

        // Rows are used again for other lines: nothing of the old line may stay.
        function test_rowsAreReused() {
            source.addLines(2000)
            const all = new Set()
            for (const node of [150, 1500, 150, 900, 1800, 151, 1]) {
                view.pointedNode = node
                view.follow(node, 0)
                tryVerify(() => view.matchBox.height > 0, 5000, "node " + node)
                waitForPolish(root.Window.window)
                verify(rows().some((item) => item.startsMatch && item.nodeId === node))
                for (const item of rows()) {
                    compare(item.Accessible.name,
                            source.data(source.index(item.index, 0), Qt.UserRole + 3)
                                  .map((span) => span.text).join(""))
                    all.add(item)
                }
            }
            verify(all.size < 120, all.size + " rows were made")
        }

        // The lines move under a mouse that stands still: that is not pointing.
        function test_follow() {
            view.height = 120
            waitForPolish(root.Window.window)
            mouseMove(view, 100, 60)
            pointed.clear()
            touched.clear()
            const last = source.rowCount() - 1
            view.follow(source.data(source.index(last - 1, 0), Qt.UserRole + 1), 0.5)
            verify(list().contentY > 0)
            wait(50)
            compare(pointed.count, 0)
            compare(touched.count, 0)
            mouseMove(view, 101, 61)
            verify(touched.count > 0)
            verify(pointed.count > 0)
        }

        function test_place() {
            source.addLines(100)
            waitForPolish(root.Window.window)
            view.goToPlace(undefined)
            const list = Finder.all(view, (item) => item instanceof Flickable)[0]
            compare(list.contentY, -list.topMargin)
            list.contentY += 217
            const place = view.place()
            const before = list.contentY
            // Something else was shown meanwhile.
            view.model = null
            view.model = source
            verify(list.contentY < before)
            view.goToPlace(place)
            fuzzyCompare(list.contentY, before, 1)
            const again = view.place()
            compare(again.nodeId, place.nodeId)
            compare(again.below, place.below)

            // Its element is gone.
            view.goToPlace({ nodeId: 99999, below: 3, hidden: 5 })
            verify(list.contentY <= 0)
        }

        function test_placeAfterWidthChange() {
            const text = "A long line that wraps differently as the window changes. ".repeat(12)
            for (let i = 0; i < 80; ++i)
                source.addLine(300 + i, 0, [{ kind: "text", text: text }])
            waitForPolish(root.Window.window)
            list().scrollTo(lines().rowTop(24) + 7)
            const place = view.place()
            pointed.clear()
            view.model = null
            view.width = 380
            waitForPolish(root.Window.window)
            view.model = source
            view.goToPlace(place)
            waitForPolish(root.Window.window)
            const restored = view.place()
            compare(restored.nodeId, place.nodeId)
            compare(restored.below, place.below)
            fuzzyCompare(restored.hidden, place.hidden, 0.01)
            compare(pointed.count, 0)
            view.width = Qt.binding(() => root.width)
        }

        function test_staleOffsetStaysWithinItsElement() {
            source.addLine(400, 0, [{ kind: "text", text: "A short element" }])
            for (let row = 0; row < 200; ++row)
                source.addLine(500 + row, 0, [{ kind: "text", text: "A following element" }])
            waitForPolish(root.Window.window)
            view.goToPlace({ nodeId: 400, below: 50, hidden: 0 })
            fuzzyCompare(list().contentY, lines().rowTop(source.lastRow(400)), 0.01)
        }

        // The dotted lines in a row.
        function dots(index) {
            return Finder.all(row(index), (item) => item instanceof Dots)
        }
        function cursor() {
            return Finder.all(view, (item) => item.objectName === "sourceCursor")[0]
        }
        function text(index) {
            return row(index).Accessible.name
        }
        // In the words of the heading, before the letter with this number: <h1> takes 40
        // pixels, and each letter ten.
        function clickHeading(letter) {
            mouseClick(row(2), 18 + 18 + 40 + 10 * letter + 1, 12)
        }
        function type(words) {
            for (const letter of words)
                keyClick(letter)
        }

        function test_dotsUnderThePointedElement() {
            compare(dots(2).length, 0)
            view.pointedNode = row(2).nodeId
            compare(dots(2).length, 1)
            fuzzyCompare(dots(2)[0].width, 10 * "How volcanoes form".length, 1)
            compare(dots(3).length, 0)
            // Not the elements in it.
            view.pointedNode = row(0).nodeId
            compare(dots(2).length, 0)
        }

        function test_typing() {
            clickHeading(4)
            verify(view.editing)
            compare(chosen.signalArguments[0][0], row(2).nodeId)
            verify(cursor())
            type("hot ")
            compare(text(2), "<h1>How hot volcanoes form</h1>")
            // The cursor goes along.
            fuzzyCompare(cursor().x, 18 + 18 + 40 + 10 * 8, 2)
            const field = Finder.all(view, (item) => item.objectName === "editField")
            compare(field.length, 1)
            fuzzyCompare(field[0].width, 10 * "How hot volcanoes form".length + 6, 2)
            keyClick(Qt.Key_Backspace)
            keyClick(Qt.Key_End)
            type("!")
            compare(text(2), "<h1>How hotvolcanoes form!</h1>")
            const editor = Finder.all(view, (item) => item.shownText !== undefined)[0]
            compare(editor.text, "How hotvolcanoes form!")
            keyClick(Qt.Key_Return)
            verify(!view.editing)
            // Nor kept.
            compare(editor.text, "")
            verify(!editor.canUndo)
            // Nothing is typed any more, and the next letters go nowhere else.
            verify(view.activeFocus)
            type("x")
            compare(text(2), "<h1>How hotvolcanoes form!</h1>")
        }

        // Below the line, and the lines after it make room. Also when it takes several lines.
        function test_remark_data() {
            return [{ tag: "wide", width: 600, lines: 1 }, { tag: "slim", width: 250, lines: 3 }]
        }
        function test_remark(data) {
            view.width = data.width
            clickHeading(0)
            const lines = Finder.all(view, (item) => item instanceof RowView)[0]
            const before = lines.rowHeight(2)
            const note = () => Finder.all(view, (item) => item.objectName === "remark")
            compare(note().length, 0)
            source.setRemark(2, 2, "Add a site after https://. Your old link still works.")
            waitForPolish(root.Window.window)
            compare(note().length, 1)
            compare(note()[0].height, 20 * data.lines + 20)
            compare(lines.rowHeight(2), before + note()[0].height + 16)
            compare(row(2).implicitHeight, lines.rowHeight(2))
            const words = Finder.all(note()[0], (item) => item instanceof UiText)[0]
            compare(words.lineCount, data.lines)
            const field = Finder.all(view, (item) => item.objectName === "editField")[0]
            compare(field.border.color, Theme.danger)
            // It stays when the kid goes on with something else.
            keyClick(Qt.Key_Return)
            compare(note().length, 1)
            source.setRemark(2, 2, "")
            compare(note().length, 0)
            compare(lines.rowHeight(2), before)
        }

        function test_foldInASlimSource() {
            source.addLine(3, 77, [{ kind: "fold", text: "+ Show <head> page information" }])
            const fold = () => {
                waitForPolish(root.Window.window)
                return Finder.all(view, (item) => item instanceof FlatButton
                                                  && item.text.startsWith("+ Show <head>"))[0]
            }
            const whole = fold().width
            view.width = 276
            verify(fold().width < whole)
            const place = Finder.placeIn(fold(), view)
            verify(place.x + place.width <= 276 - 18)
        }

        function test_puttingBack_data() {
            return [{ tag: "mouse" }, { tag: "keyboard" }]
        }
        function test_puttingBack(data) {
            const lines = Finder.all(view, (item) => item instanceof RowView)[0]
            const before = lines.rowHeight(2)
            const button = () => Finder.all(view, (item) => item instanceof LinkButton)[0]
            verify(!button())
            source.setReplaced(2, true)
            waitForPolish(root.Window.window)
            compare(lines.rowHeight(2), before + 60 + 16)
            compare(row(2).implicitHeight, lines.rowHeight(2))
            const note = Finder.all(view, (item) => item.objectName === "remark")[0]
            const place = Finder.placeIn(button(), note)
            compare(place.y + place.height, note.height - 10)
            if (data.tag === "mouse") {
                mouseClick(button())
            } else {
                button().forceActiveFocus(Qt.TabFocusReason)
                keyClick(Qt.Key_Return)
            }
            verify(!button())
            compare(lines.rowHeight(2), before)
        }

        function test_escapeBringsBack() {
            clickHeading(0)
            type("Oh ")
            keyClick(Qt.Key_Escape)
            verify(!view.editing)
            compare(text(2), "<h1>How volcanoes form</h1>")
        }

        // A click somewhere else is the end of it.
        function test_clickingAway() {
            clickHeading(0)
            type("Oh ")
            mouseClick(row(0), 60, 10)
            verify(!view.editing)
            compare(text(2), "<h1>Oh How volcanoes form</h1>")
            verify(view.activeFocus)
        }

        function test_selectingWithTheMouse() {
            clickHeading(6)
            // A second click right away means the word.
            clickHeading(6)
            type("glaciers")
            compare(text(2), "<h1>How glaciers form</h1>")
            const at = (letter) => 18 + 18 + 40 + 10 * letter + 1
            wait(Application.styleHints.mouseDoubleClickInterval + 50)
            mousePress(row(2), at(0), 12)
            mouseMove(row(2), at(2), 12)
            mouseMove(row(2), at(3), 12)
            mouseRelease(row(2), at(3), 12)
            type("Do")
            compare(text(2), "<h1>Do glaciers form</h1>")
        }

        // Everything is deleted, and there is still a place to write.
        function test_nothingLeft() {
            clickHeading(0)
            keyClick(Qt.Key_A, Qt.ControlModifier)
            keyClick(Qt.Key_Delete)
            compare(text(2), "<h1></h1>")
            verify(view.editing)
            keyClick(Qt.Key_Return)
            clickHeading(0)
            verify(view.editing)
            type("Lava")
            compare(text(2), "<h1>Lava</h1>")
        }

        // The element stays the pointed one, wherever the mouse goes.
        function test_pointingStaysWhileTyping() {
            clickHeading(0)
            view.release()
            pointed.clear()
            mouseMove(row(3), 60, 10)
            mouseMove(row(5), 60, 10)
            compare(pointed.count, 0)
        }

        // The page takes away what is typed into.
        function test_elementGoes() {
            clickHeading(0)
            source.page = "night-sky"
            verify(!view.editing)
            waitForPolish(root.Window.window)
            verify(!cursor())
        }

        function test_piecesWithTheKeyboard() {
            source.addLine(50, 0, [{ kind: "tag", text: "<a" }, { kind: "attribute", text: " href=\"" },
                                   { kind: "attribute", text: "/x", node: 50, attribute: "href", start: 0 },
                                   { kind: "attribute", text: "\"" }, { kind: "tag", text: ">" },
                                   { kind: "text", text: "Go", node: 51, attribute: "", start: 0 },
                                   { kind: "tag", text: "</a>" }])
            waitForPolish(root.Window.window)
            view.forceActiveFocus(Qt.TabFocusReason)
            view.pointedNode = 50
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Return)
            verify(view.editing)
            type("y")
            // Tab goes on to the next piece without typing into it yet.
            keyClick(Qt.Key_Tab)
            verify(!view.editing)
            type("z")
            compare(text(8), "<a href=\"/xy\">Go</a>")
            keyClick(Qt.Key_Return)
            type("!")
            keyClick(Qt.Key_Return)
            compare(text(8), "<a href=\"/xy\">Go!</a>")
            keyClick(Qt.Key_Backtab)
            keyClick(Qt.Key_Return)
            type("z")
            compare(text(8), "<a href=\"/xyz\">Go!</a>")
            keyClick(Qt.Key_Escape)
            // After the last one the keyboard goes on to whatever comes next.
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Tab)
            verify(!row(8).current || row(8).currentSpan < 0)
        }

        function test_foldWithMouse() {
            mouseClick(foldButton(4))
            compare(source.rowCount(), 11)
            tryVerify(() => rows().length === 11)
            compare(foldButton(4).text, "- Hide <svg> picture code")
            mouseClick(foldButton(4))
            compare(source.rowCount(), 8)
        }

        function test_foldInsideALine() {
            source.addLine(50, 51, [{ kind: "tag", text: "<div" }, { kind: "fold", text: " +1" },
                                    { kind: "tag", text: ">" }])
            tryVerify(() => rows().length === 9)
            const toggled = createTemporaryObject(spy, root, { target: row(8),
                                                              signalName: "foldToggled" })
            const fold = findChild(row(8), "inlineFold")
            verify(fold && fold.width > 0 && fold.color === Theme.fold)
            mouseClick(fold)
            compare(toggled.count, 1)
            compare(toggled.signalArguments[0][0], 51)
        }

        function test_keyboard() {
            view.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Home)
            compare(pointed.signalArguments.pop()[0], 1)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Down)
            compare(pointed.signalArguments.pop()[0], 3)
            verify(row(2).current)
            keyClick(Qt.Key_Up)
            compare(pointed.signalArguments.pop()[0], 2)
            for (const key of [Qt.Key_Return, Qt.Key_Space]) {
                keyClick(Qt.Key_Home)
                for (let i = 0; i < 4; ++i)
                    keyClick(Qt.Key_Down)
                keyClick(key)
                compare(source.rowCount(), 11)
                keyClick(key)
                compare(source.rowCount(), 8)
            }
            keyClick(Qt.Key_End)
            verify(row(7).current)
        }

        function test_pointingWithTheMouse() {
            mouseMove(row(3), 200, 20)
            tryCompare(pointed, "count", 1)
            compare(pointed.signalArguments[0][0], 4)
        }

        function test_pointingChangesNoLineBreak() {
            const heights = rows().map((item) => item.height)
            for (const node of [1, 2, 3, 4, 5, 6, 7]) {
                view.pointedNode = node
                waitForPolish(root.Window.window)
                compare(rows().map((item) => item.height), heights)
            }
        }

        function test_matchBox() {
            compare(view.matchBox.width, 0)
            view.pointedNode = 3
            const place = Finder.placeIn(row(2), view)
            fuzzyCompare(view.matchBox.y, place.y, 0.51)
            fuzzyCompare(view.matchBox.height, place.height, 0.51)
            compare(view.matchBox.x, 18)
            compare(view.matchBox.width, view.width - 36)
        }

        function test_matchBoxFollowsNewLines() {
            view.pointedNode = 6
            const before = view.matchBox.y
            source.toggleFold(5)
            tryVerify(() => view.matchBox.y > before + 60)
            fuzzyCompare(view.matchBox.y, Finder.placeIn(row(8), view).y, 0.51)
            source.toggleFold(5)
            tryVerify(() => view.matchBox.y === before)
        }

        function test_longPage() {
            source.addLines(20000)
            // Only the lines near the visible ones exist.
            tryVerify(() => rows().length < 60)
            // The article starts above and ends far below.
            view.pointedNode = 1
            tryCompare(view.matchBox, "height", view.height - 14)

            view.pointedNode = 10100
            tryCompare(view.matchBox, "height", 0)
            view.revealMatch()
            tryVerify(() => view.matchBox.height > 0)
            waitForPolish(root.Window.window)
            const found = rows().find((item) => item.nodeId === 10100)
            fuzzyCompare(view.matchBox.y, Finder.placeIn(found, view).y, 0.51)

            // All of the article is around now, but neither of its ends.
            view.pointedNode = 1
            tryCompare(view.matchBox, "height", view.height)
            // The heading is far below, the header far above.
            view.pointedNode = 3
            compare(view.matchBox.height, 0)
            view.pointedNode = 2
            compare(view.matchBox.height, 0)
        }

        // Every line is as high as it was said to be before there was an item for it.
        function compareHeights() {
            const all = lines()
            compare(all.corrections, 0)
            for (const item of rows()) {
                compare(item.implicitHeight, all.rowHeight(item.index), "row " + item.index)
                fuzzyCompare(item.y, all.rowTop(item.index), 0.001)
            }
        }
        function test_heightsAreExact_data() {
            return [620, 480, 333, 190, 70].map((width) => ({ tag: width, width: width }))
        }
        function test_heightsAreExact(data) {
            const word = "abcdefghijklmnopqrstuvwxyz-0123456789 "
            for (let i = 0; i < 300; ++i) {
                const text = word.repeat(1 + i % 9).slice(i % 31)
                source.addLine(300 + i, i % 7 === 0 ? 9000 + i : 0,
                               i % 11 === 0 ? [{ kind: "fold", text: "+ Show" }]
                                            : [{ kind: "tag", text: "<p" },
                                               { kind: "attribute", text: " id=\"" + i + "\"" },
                                               { kind: "tag", text: ">" },
                                               { kind: "text", text: (i % 5 ? "" : "  \t") + text }])
            }
            view.width = data.width
            let seen = 0
            for (let row = 0; row < source.rowCount(); row = rows().pop().index + 1) {
                list().scrollTo(lines().rowTop(row))
                lines().settle()
                compareHeights()
                seen += rows().length
            }
            verify(seen >= source.rowCount())
            // The last line ends where the view does.
            list().scrollTo(Infinity)
            lines().settle()
            const end = lines().rowTop(source.rowCount()) - list().contentY
            fuzzyCompare(end, view.height - 16, 1)
            view.width = Qt.binding(() => root.width)
        }

        // What the user looks at stays in its place, whatever comes or goes above it.
        function test_changesAboveMoveNothing() {
            source.addLines(400)
            view.height = 300
            list().scrollTo(lines().rowTop(200) - 40)
            lines().settle()
            const watched = source.data(source.index(203, 0), Qt.UserRole + 1)
            const place = () => placeOf(source.firstRow(watched))
            const before = place()
            const offset = list().contentY
            const wait = () => waitForPolish(root.Window.window)

            source.addLines(30)
            compare(place(), before)
            wait()
            compare(place(), before)
            source.toggleFold(5)
            wait()
            compare(place(), before)
            source.setInlineStyle(3, "font-size: 40px; color: rebeccapurple; margin: 0 auto 3px")
            wait()
            compare(place(), before)
            source.toggleFold(5)
            source.setInlineStyle(3, "")
            wait()
            compare(place(), before)
            // Nothing had to scroll for that, so nothing that scrolls was interrupted.
            compare(list().contentY, offset)
            compareHeights()

            // The first line is still at the top when one goes there.
            list().scrollTo(-Infinity)
            lines().settle()
            fuzzyCompare(placeOf(0), 14, 1)
            compare(row(0).Accessible.name, "<article>")
        }

        // The line that is pointed at holds its place, not the first one that can be seen.
        function test_pointedLineStays() {
            source.addLines(100)
            view.pointedNode = 150
            list().scrollTo(lines().rowTop(source.firstRow(150)) - 200)
            lines().settle()
            const before = view.matchBox.y
            // Another width breaks lines above it differently.
            for (let i = 0; i < 9; ++i)
                source.addLine(500 + i, 0, [{ kind: "text", text: "long ".repeat(40) }])
            view.width = 200
            waitForPolish(root.Window.window)
            fuzzyCompare(view.matchBox.y, before, 0.51)
            view.width = Qt.binding(() => root.width)
            waitForPolish(root.Window.window)
            fuzzyCompare(view.matchBox.y, before, 0.51)
        }

        // At the very top the first line stays, also when it is a new one.
        function test_topStaysTop() {
            fuzzyCompare(placeOf(0), 14, 0.001)
            source.addLines(20)
            waitForPolish(root.Window.window)
            fuzzyCompare(placeOf(0), 14, 0.001)
        }

        // The matched row can be made after the highlight, and pooled again afterwards.
        function test_matchTextAfterScrollingIntoView() {
            source.addLines(400)
            view.pointedNode = 300
            waitForPolish(root.Window.window)
            verify(view.firstRow === null)
            compare(view.matchTextEnd, view.width)
            for (let i = 0; i < 2; ++i) {
                view.revealMatch()
                waitForPolish(root.Window.window)
                const first = row(source.firstRow(300))
                compare(view.firstRow, first)
                compare(view.matchTextEnd, first.textEnd)
                verify(view.matchBox.height > 0)
                list().scrollTo(-Infinity)
                waitForPolish(root.Window.window)
                verify(view.firstRow === null)
                compare(view.matchTextEnd, view.width)
            }
        }

        // A mouse that stands still points at nothing, whatever scrolls the lines under it.
        function test_scrollingPointsAtNothing() {
            source.addLines(400)
            waitForPolish(root.Window.window)
            mouseMove(view, 100, 200)
            const ways = [
                () => { mouseWheel(view, 100, 200, 0, -120); mouseWheel(view, 100, 200, 0, -120) },
                () => mouseWheel(view, 100, 200, 0, -15),
                () => view.follow(300, 0.5),
                () => list().scrollTo(list().contentY + 500),
                () => source.toggleFold(5)
            ]
            for (const way of ways) {
                pointed.clear()
                const offset = list().contentY
                way()
                if (way !== ways[4])
                    tryVerify(() => list().contentY !== offset)
                tryVerify(() => !view.scrolled)
                compare(pointed.count, 0)
                if (way !== ways[4])
                    verify(list().contentY !== offset)
            }
            // The mouse itself points again, and at the line it is on now.
            mouseMove(view, 101, 200)
            compare(pointed.count, 1)
            const line = lines().rowAt(list().contentY + 200)
            compare(pointed.signalArguments[0][0], lines().value(line, "nodeId"))
        }

        // A mouse that moves while the lines still do has to move once more afterwards.
        function test_nothingIsMeantWhileLinesMove() {
            source.addLines(400)
            waitForPolish(root.Window.window)
            mouseMove(view, 100, 200)
            pointed.clear()
            mouseWheel(view, 100, 200, 0, -120)
            verify(view.scrolled)
            mouseMove(view, 100, 240)
            compare(pointed.count, 0)
            tryVerify(() => !view.scrolled)
            compare(pointed.count, 0)
            mouseMove(view, 100, 241)
            compare(pointed.count, 1)
        }

        // A hold can expire just as scrolling starts, before the first new frame.
        function test_scrollStartsDuringAHold() {
            source.addLines(400)
            waitForPolish(root.Window.window)
            list().scrollTo(lines().rowTop(100))
            waitForPolish(root.Window.window)
            view.held = true
            mouseMove(view, 100, 200)
            pointed.clear()
            mouseWheel(view, 100, 200, 0, -120)
            verify(view.scrolled)
            view.held = false
            compare(pointed.count, 0)
            tryVerify(() => !view.scrolled)
            compare(pointed.count, 0)
        }

        // The keyboard's line goes with its text when others come.
        function test_keyboardKeepsItsLine() {
            view.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_End)
            keyClick(Qt.Key_Up)
            const node = pointed.signalArguments.pop()[0]
            source.addLines(50)
            keyClick(Qt.Key_Return)
            compare(chosen.signalArguments.pop()[0], node)
        }

        // Screen readers get the lines in the order they are read.
        function test_orderForScreenReaders() {
            source.addLines(600)
            for (const place of [0, 300, 700, 650, 9000, 8900, 9300, 0]) {
                list().scrollTo(place)
                lines().settle()
                const order = Array.from(lines().children)
                                   .filter((item) => item instanceof SourceRow && item.inUse)
                                   .map((item) => item.index)
                compare(order, order.slice().sort((a, b) => a - b))
                compare(list().Accessible.role, Accessible.List)
            }
        }

        function test_partlyVisible() {
            view.height = 80
            view.pointedNode = 3
            tryVerify(() => view.matchBox.height > 0 && view.matchBox.height < 10)
            compare(view.matchBox.y + view.matchBox.height, 80)
        }
    }

    Component {
        id: spy

        SignalSpy {}
    }
}
