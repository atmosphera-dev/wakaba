// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 629
    height: 794

    FakeStyleModel {
        id: styles
    }
    FakeSourceModel {
        id: source

        page: "volcanoes"
    }
    SourcePane {
        id: pane

        width: parent.width
        height: parent.height
        hasPage: true
        sourceModel: source
        stylesModel: styles
        pointedNode: 3
    }
    SignalSpy {
        id: pointed

        target: pane
        signalName: "pointed"
    }

    TestCase {
        name: "ColorMixer"
        when: windowShown

        function swatch() {
            return Finder.all(pane, (item) => item.Accessible.name === "Mix color")[0]
        }
        // Popups are above everything else in the window.
        function sliders() {
            return Finder.all(root.Window.contentItem.parent ?? root.Window.contentItem,
                              (item) => item instanceof ColorSlider)
        }
        function inMixer(name) {
            return Finder.all(root.Window.contentItem, (item) => item.Accessible.name === name)[0]
        }
        function color() {
            return styles.data(styles.index(1, 0), Qt.UserRole + 6)
        }
        function openMixer() {
            mouseClick(swatch())
            tryVerify(() => pane.changing && sliders().length === 3)
            waitForPolish(root.Window.window)
        }

        function init() {
            root.width = 629
            styles.page = ""
            styles.page = "volcanoes"
            styles.nodeId = 3
            // A line that was clicked is kept until the mouse leaves the source, which it
            // never does here.
            Finder.all(pane, (item) => item instanceof SourceView)[0].release()
            waitForPolish(root.Window.window)
        }
        function cleanup() {
            styles.nodeId = 0
            tryVerify(() => !pane.changing)
        }

        function test_dragging() {
            openMixer()
            const red = inMixer("Red")
            const y = red.height / 2
            const start = Finder.placeIn(red, root)
            mousePress(red, 10 + (red.width - 20) * 38 / 255, y)
            mouseMove(red, red.width / 2, y)
            const middle = Math.round(color().r * 255)
            verify(Math.abs(middle - 128) <= 2, middle)
            compare(sliders()[0].amount, middle)
            // Live, and only this part.
            mouseMove(red, red.width + 50, y)
            compare(String(color()), "#ff3653")
            mouseRelease(red, red.width + 50, y)
            compare(Finder.placeIn(red, root), start)
            const texts = Finder.all(pane, (item) => item instanceof UiText)
                                .map((item) => item.text)
            verify(texts.includes("#FF3653"))
            verify(texts.includes("was #263653"))
            // It gets its place when it is drawn.
            waitForPolish(root.Window.window)
            mouseClick(inMixer("Undo color"))
            compare(String(color()), "#263653")
        }

        function test_keyboard() {
            swatch().forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            tryVerify(() => inMixer("Red")?.visualFocus)
            keyClick(Qt.Key_Right)
            keyClick(Qt.Key_Right)
            keyClick(Qt.Key_Left)
            compare(String(color()), "#273653")
            keyClick(Qt.Key_PageUp)
            compare(String(color()), "#373653")
            keyClick(Qt.Key_Tab)
            verify(inMixer("Green").visualFocus)
            keyClick(Qt.Key_PageDown)
            keyClick(Qt.Key_PageDown)
            keyClick(Qt.Key_PageDown)
            keyClick(Qt.Key_PageDown)
            compare(String(color()), "#370053")
            keyClick(Qt.Key_Escape)
            tryVerify(() => !pane.changing)
            verify(swatch().visualFocus)
        }

        function test_transparency() {
            styles.setColor(1, "#80102030")
            waitForPolish(root.Window.window)
            openMixer()
            inMixer("Blue").forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Right)
            compare(String(color()), "#80102031")
        }

        // The mouse is on lines that the mixer has covered. They aren't meant.
        function test_whatWasCovered() {
            openMixer()
            const lines = Finder.all(pane, (item) => item instanceof SourceView)[0]
            const row = Finder.all(pane, (item) => item instanceof SourceRow && item.nodeId === 4)[0]
            const place = Finder.placeIn(inMixer("Red"), root)
            mouseMove(root, place.x + 40, place.y + 5)
            pointed.clear()
            keyClick(Qt.Key_Escape)
            tryVerify(() => sliders().length === 0)
            for (let i = 0; i < 5; ++i)
                mouseMove(root, place.x + 40 + i, place.y + 5 + i)
            verify(row)
            const at = Finder.placeIn(row, root)
            mouseMove(root, at.x + 60, at.y + 8)
            wait(150)
            compare(pointed.count, 0)
            verify(lines.kept)
        }

        function test_closing_data() {
            return [{ tag: "X" }, { tag: "elsewhere" }, { tag: "swatch" }, { tag: "element" },
                    { tag: "side goes away" }]
        }
        function test_closing(data) {
            openMixer()
            if (data.tag === "X")
                mouseClick(inMixer("Close color mixer"))
            else if (data.tag === "elsewhere")
                mouseClick(root, 300, 200)
            else if (data.tag === "swatch")
                mouseClick(swatch())
            else if (data.tag === "element")
                styles.nodeId = 4
            else
                pane.visible = false
            const mixing = Finder.all(pane, (item) => item instanceof StylesView)[0]
            tryVerify(() => !mixing?.mixing && sliders().length === 0)
            if (data.tag === "X")
                verify(swatch().activeFocus)
            pane.visible = true
            waitForPolish(root.Window.window)
            // It opens again.
            openMixer()
        }

        // The rule stays readable while mixing.
        function test_place_data() {
            return [{ tag: "wide", width: 629, mixer: 376 }, { tag: "slim", width: 220, mixer: 192 }]
        }
        function test_place(data) {
            root.width = data.width
            waitForPolish(root.Window.window)
            openMixer()
            const plate = sliders()[0].parent.parent
            compare(plate.width, data.mixer)
            const place = Finder.placeIn(plate, root)
            const rule = Finder.placeIn(Finder.all(pane, (item) => item instanceof StylesView)[0], root)
            fuzzyCompare(place.y + place.height, rule.y - 9, 1)
            verify(place.x >= 0 && place.x + place.width <= root.width)
            verify(place.y >= 0)
        }

        // The mouse passes over the code on its way to the mixer.
        function test_keepsTheElement() {
            pointed.clear()
            openMixer()
            mouseMove(root, 200, 60)
            mouseMove(root, 200, 90)
            compare(pointed.count, 0)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !pane.changing)
            mouseMove(root, 200, 250)
            tryVerify(() => pointed.count > 0)
        }
    }
}
