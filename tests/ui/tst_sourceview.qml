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
            return Finder.all(view, (item) => item instanceof SourceRow)
                         .sort((a, b) => a.index - b.index)
        }
        function row(index) {
            const found = rows().find((item) => item.index === index)
            verify(found, "row " + index)
            return found
        }
        function foldButton(index) {
            return Finder.all(row(index), (item) => item instanceof FlatButton)[0]
        }

        function init() {
            view.pointedNode = 0
            view.release()
            source.page = ""
            source.page = "volcanoes"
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

            row(2).ListView.view.forceActiveFocus()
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
            const list = row(0).ListView.view
            const node = row(5).nodeId
            view.pointedNode = node
            const line = row(5)
            mouseMove(line, 60, 10)
            pointed.clear()
            view.height = line.y - list.contentY + 5
            tryVerify(() => view.matchBox.height > 0)
            verify(line.y >= list.contentY)
            verify(line.y + line.height <= list.contentY + view.height)
            verify(view.matchBox.y + view.matchBox.height <= view.height)
            wait(50)
            compare(pointed.count, 0)

            // What was out of view before is not brought back.
            view.height = Qt.binding(() => root.height)
            view.height = 60
            list.positionViewAtBeginning()
            const offset = list.contentY
            view.height = 50
            compare(list.contentY, offset)
        }

        // The same for an element that goes on far below.
        function test_lessRoomForALongElement() {
            for (let i = 0; i < 60; ++i)
                source.addLine(77, 0, [{ kind: "text", text: "Line " + i }])
            const start = source.firstRow(77)
            view.pointedNode = 77
            tryVerify(() => view.matchBox.height > 100)
            const list = row(0).ListView.view
            view.height = row(start).y - list.contentY + 10
            verify(view.matchBox.height > 0)
            compare(view.matchBox.y + view.matchBox.height, view.height)
        }

        function test_longElementComesUpToBeRead() {
            source.addLines(200)
            for (let i = 0; i < 60; ++i)
                source.addLine(77, 0, [{ kind: "text", text: "Line " + i }])
            const list = row(0).ListView.view
            const top = () => view.firstRow.y - list.contentY
            view.pointedNode = 77
            view.revealMatch()
            fuzzyCompare(top(), view.height / 4, 1)
            fuzzyCompare(view.matchBox.height, view.height * 3 / 4, 2)
            const offset = list.contentY
            view.revealMatch()
            compare(list.contentY, offset)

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
            const list = row(0).ListView.view
            const all = new Set()
            for (const node of [150, 1500, 150, 900, 1800, 151, 1]) {
                view.pointedNode = node
                view.follow(node, 0)
                tryVerify(() => view.matchBox.height > 0, 5000, "node " + node)
                waitForPolish(root.Window.window)
                const lit = rows().filter((item) => item.inUse && item.inMatch)
                compare(view.rowsInMatch, lit.length)
                compare(view.firstRow?.nodeId, node)
                for (const item of rows().filter((item) => item.inUse)) {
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
            const list = row(0).ListView.view
            const last = source.rowCount() - 1
            view.follow(source.data(source.index(last - 1, 0), Qt.UserRole + 1), 0.5)
            verify(list.contentY > 0)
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
            const list = Finder.all(view, (item) => item instanceof ListView)[0]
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

        function test_foldWithMouse() {
            mouseClick(foldButton(4))
            compare(source.rowCount(), 11)
            tryVerify(() => rows().length === 11)
            compare(foldButton(4).text, "- Hide <svg> picture code")
            mouseClick(foldButton(4))
            compare(source.rowCount(), 8)
        }

        function test_foldInsideALine() {
            source.addLine(50, 51, [{ kind: "tag", text: "<div" }, { kind: "fold", text: " ..." },
                                    { kind: "tag", text: ">" }])
            tryVerify(() => rows().length === 9)
            const toggled = createTemporaryObject(spy, root, { target: row(8),
                                                              signalName: "foldToggled" })
            // The fold follows four letters of ten pixels.
            mouseClick(row(8), 18 + 18 + 65, row(8).height / 2)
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
