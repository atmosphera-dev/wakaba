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
    height: 200

    FakeStyleModel {
        id: styles
    }
    StylesView {
        id: view

        width: parent.width
        height: parent.height
        model: styles
    }

    SignalSpy { id: chosen; target: styles; signalName: "chosen" }
    SignalSpy { id: moved; target: styles; signalName: "dataChanged" }

    TestCase {
        name: "StylesView"
        when: windowShown

        function scrubber() {
            return Finder.all(view, (item) => item instanceof NumberScrubber)[0]
        }
        function withName(name) {
            return Finder.all(view, (item) => item.Accessible.name === name)[0]
        }
        function texts() {
            return Finder.all(view, (item) => item instanceof UiText).map((item) => item.text)
        }
        function size() {
            return styles.data(styles.index(0, 0), Qt.UserRole + 4)
        }

        function test_transparentSwatch() {
            const row = Finder.all(view, (item) => item instanceof StyleRow
                                                   && item.kind === "color")[0]
            const squares = () => Finder.all(row, (item) => item instanceof Rectangle
                                       && Qt.colorEqual(item.color, Theme.swatchSquare)).length
            compare(squares(), 0)
            styles.setColor(1, "#80ff0000")
            compare(squares(), 2)
            styles.setColor(1, "#ff0000")
            tryVerify(() => squares() === 0)
        }

        function init() {
            styles.page = ""
            styles.page = "volcanoes"
            styles.nodeId = 3
            waitForPolish(root.Window.window)
        }

        function test_rule() {
            compare(texts(), ["CSS", "Reload to undo all changes", "h1", " {",
                              "font-size: ", "48", "px;", "color: ", "#263653", ";",
                              "+ Add a line", "}"])
            styles.nodeId = 4
            compare(texts().slice(2, 7), ["p", " {", "font-size: ", "18", "px;"])
        }

        // One step goes as far as everywhere else.
        function test_wheel() {
            view.height = 70
            const area = Finder.all(view, (item) => item instanceof Flickable)[0]
            mouseWheel(view, 100, 40, 0, -120)
            tryCompare(area, "contentY", 48)
            mouseWheel(view, 100, 40, 0, 120)
            tryCompare(area, "contentY", 0)
            view.height = Qt.binding(() => root.height)
        }

        function test_dragging() {
            const number = scrubber()
            const y = number.height / 2
            mousePress(number, 5, y)
            mouseMove(number, 15, y)
            compare(size(), 58)
            // Live, and with where it came from.
            verify(texts().includes("58"))
            verify(texts().includes("was 48px"))
            mouseMove(number, 33, y)
            compare(size(), 76)
            mouseMove(number, -500, y)
            compare(size(), 1)
            mouseMove(number, 5, y)
            compare(size(), 48)
            verify(!texts().includes("was 48px"))
            mouseRelease(number, 5, y)
            mouseMove(number, 40, y)
            compare(size(), 48)
        }

        // The press alone already says which element is meant, before anything changes.
        function test_pressIsAChoice_data() {
            return [{ tag: "number", place: () => scrubber() },
                    { tag: "text", place: () => Finder.all(view, (item) => item.text === "color: ")[0] }]
        }
        function test_pressIsAChoice(data) {
            const place = data.place()
            chosen.clear()
            moved.clear()
            mousePress(place, 3, place.height / 2)
            compare(chosen.count, 1)
            compare(moved.count, 0)
            mouseMove(place, 13, place.height / 2)
            compare(chosen.count, 1)
            mouseRelease(place, 13, place.height / 2)
        }

        function test_draggingBesideTheNumber() {
            const number = scrubber()
            mouseDrag(number, -4, number.height / 2, 20, 0)
            compare(size(), 68)
        }

        function test_numberWithKeyboard() {
            scrubber().forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Up)
            keyClick(Qt.Key_Right)
            compare(size(), 50)
            keyClick(Qt.Key_PageUp)
            compare(size(), 60)
            keyClick(Qt.Key_PageDown)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Left)
            compare(size(), 48)
        }

        function field() {
            return Finder.all(view, (item) => item instanceof StyleField)[0]
        }
        function type(words) {
            for (const letter of words)
                keyClick(letter)
        }

        // A click types, a drag drags. The hand may shake a little.
        function test_typingASize() {
            const number = scrubber()
            mousePress(number, 9, 10)
            mouseMove(number, 11, 10)
            mouseRelease(number, 11, 10)
            compare(size(), 48)
            verify(view.typing)
            verify(!scrubber())
            verify(field().activeFocus)
            // The cursor is where the click was.
            compare(field().cursorPosition, 1)
            type("2")
            compare(size(), 428)
            verify(texts().includes("was 48px"))
            keyClick(Qt.Key_A, Qt.ControlModifier)
            type("64")
            compare(size(), 64)
            keyClick(Qt.Key_Return)
            verify(!view.typing)
            verify(!field())
            compare(scrubber().value, 64)
            verify(scrubber().activeFocus)
            // Enter also starts it, and Escape takes it back.
            keyClick(Qt.Key_Return)
            verify(field().activeFocus)
            compare(field().cursorPosition, 2)
            type("0")
            compare(size(), 640)
            keyClick(Qt.Key_Escape)
            compare(size(), 64)
            verify(scrubber().activeFocus)
        }

        // What is wrong stays with its note, until it is typed again or taken back.
        function test_typingWhatIsNoColor() {
            const words = Finder.all(view, (item) => item instanceof TypeableText)[0]
            const height = view.implicitHeight
            mouseClick(words)
            keyClick(Qt.Key_A, Qt.ControlModifier)
            type("bluu")
            verify(field().wrong)
            verify(texts().includes("That is not a color"))
            mouseClick(view, 5, 5)
            verify(!view.typing)
            compare(field().text, "bluu")
            compare(view.implicitHeight, height)
            mouseClick(field(), field().width - 2, 10)
            verify(view.typing)
            keyClick(Qt.Key_Backspace)
            type("e")
            compare(texts().filter((text) => text.startsWith("That")).length, 0)
            keyClick(Qt.Key_Return)
            verify(!field())
            verify(texts().includes("#0000FF"))
        }

        function test_addingALine() {
            const add = () => withName("+ Add a line")
            waitForPolish(root.Window.window)
            mouseClick(add())
            verify(field().activeFocus)
            compare(field().width, 270)
            verify(texts().includes("letter-spacing: 3px"))
            type("opacity")
            verify(!texts().includes("letter-spacing: 3px"))
            keyClick(Qt.Key_Return)
            verify(texts().includes("Write it like letter-spacing: 3px"))
            mouseClick(withName("Undo the new line"))
            verify(!field())
            verify(add())
            add().forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            type("opacity: 0.5")
            // The next one at once.
            waitForPolish(root.Window.window)
            mouseClick(add())
            verify(field().activeFocus)
            compare(field().text, "")
            type("opacity: 1")
            keyClick(Qt.Key_Return)
            verify(!field())
            verify(add().activeFocus)
        }

        // The line stays in the window when the page and its profile go.
        function test_lineForAnotherPage() {
            waitForPolish(root.Window.window)
            mouseClick(withName("+ Add a line"))
            const line = field()
            type("abc")
            for (let i = 0; i < 3; ++i)
                keyClick(Qt.Key_Backspace)
            compare(line.text, "")
            verify(line.canUndo)
            keyClick(Qt.Key_Return)
            view.model = null
            wait(0)
            view.model = styles
            waitForPolish(root.Window.window)
            mouseClick(withName("+ Add a line"))
            compare(field(), line)
            verify(!line.canUndo)
            keyClick(Qt.Key_Escape)
        }

        function test_undo_data() {
            return [{ tag: "mouse" }, { tag: "keyboard" }]
        }
        function test_undo(data) {
            verify(!withName("Undo font size"))
            styles.setNumber(0, 76)
            styles.setColor(1, "#ff0000")
            const undo = withName("Undo font size")
            verify(undo)
            waitForPolish(root.Window.window)
            if (data.tag === "mouse") {
                mouseClick(undo)
            } else {
                scrubber().forceActiveFocus(Qt.TabFocusReason)
                keyClick(Qt.Key_Tab)
                verify(undo.activeFocus)
                keyClick(Qt.Key_Return)
            }
            compare(size(), 48)
            verify(!withName("Undo font size"))
            // The other change stays.
            verify(texts().includes("was #263653"))
            waitForPolish(root.Window.window)
            mouseClick(withName("Undo color"))
            verify(!texts().includes("was #263653"))
        }

        function test_baselines() {
            styles.setNumber(0, 76)
            const line = Finder.all(view, (item) => item instanceof UiText)
                               .filter((item) => ["font-size: ", "76", "px;", "was 48px", "Undo"]
                                                 .includes(item.text))
            compare(line.length, 5)
            const baselines = line.map((item) => Finder.placeIn(item, view).y + item.baselineOffset)
            for (const baseline of baselines)
                fuzzyCompare(baseline, baselines[0], 0.51)
        }

        // However slim the view is, a change can be undone.
        function test_slimView() {
            styles.setNumber(0, 76)
            const height = view.implicitHeight
            view.width = 220
            waitForPolish(root.Window.window)
            verify(view.implicitHeight > height)
            for (const name of ["Drag font size", "Undo font size"]) {
                const place = Finder.placeIn(withName(name), view)
                verify(place.x >= 0 && place.x + place.width <= view.width, name)
            }
            mouseClick(withName("Undo font size"))
            compare(size(), 48)
            view.width = Qt.binding(() => root.width)
        }

        function test_insistenceKeepsUndoWithinThePane() {
            styles.setNumber(0, 76)
            view.width = 220
            const row = Finder.all(view, (item) => item instanceof StyleRow
                                                  && item.name === "font-size")[0]
            row.insists = true
            waitForPolish(root.Window.window)
            const undo = withName("Undo font size")
            const place = Finder.placeIn(undo, view)
            verify(place.x >= 0 && place.x + place.width <= view.width)
            mouseClick(undo)
            compare(size(), 48)
            view.width = Qt.binding(() => root.width)
        }

        function test_noElement() {
            styles.nodeId = 0
            compare(styles.label, "")
            verify(!scrubber())
        }
    }
}
