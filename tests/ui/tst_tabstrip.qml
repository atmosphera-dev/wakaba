// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 1000
    height: 60

    ListModel {
        id: tabs
    }
    TabStrip {
        id: strip

        x: 10
        y: 10
        width: 420
        tabs: tabs
    }
    SignalSpy {
        id: chosen

        target: strip
        signalName: "tabChosen"
    }
    SignalSpy {
        id: added

        target: strip
        signalName: "newTabRequested"
    }
    TextMetrics {
        id: metrics

        font: Theme.controlFont
        elide: Text.ElideRight
    }

    TestCase {
        name: "TabStrip"
        when: windowShown

        readonly property var titles: ["Volcanoes", "World atlas", "Rock types", "Loading",
                                       "Night sky", "Moon phases", "Minerals", "Mammals"]

        function item(tabId) {
            return Finder.all(strip, (item) => item instanceof TabItem)
                         .find((item) => item.tabId === tabId)
        }
        function button(name) {
            return Finder.all(strip, (item) => item instanceof FlatButton
                                               && item.Accessible.name === name)[0]
        }
        function area() {
            return Finder.all(strip, (item) => item instanceof ScrollArea)[0]
        }
        function inView(thing) {
            const place = Finder.placeIn(thing, area())
            return place.x >= -0.01 && place.x + place.width <= area().width + 0.01
        }
        function fill(count) {
            tabs.clear()
            for (let i = 0; i < count; ++i)
                tabs.append({ tabId: i + 1, title: titles[i], loading: false, asking: false })
        }

        function init() {
            strip.compact = false
            strip.width = 420
            strip.activeTab = 1
            fill(8)
            tryVerify(() => area().offset === 0)
            waitForPolish(root.Window.window)
            chosen.clear()
            added.clear()
        }

        function test_roomForAll() {
            strip.width = 900
            fill(4)
            waitForPolish(root.Window.window)
            compare(item(1).width, 184)
            compare(button("Add tab").x, 4 * 188)
        }

        function test_titlesStayReadable() {
            for (let i = 0; i < titles.length; ++i) {
                const text = Finder.all(item(i + 1), (child) => child instanceof UiText)[0]
                metrics.text = titles[i]
                metrics.elideWidth = text.width
                const letters = metrics.elidedText.replace("\u2026", "").length
                verify(letters >= 5, metrics.elidedText)
            }
        }

        function test_activeTabIsInView() {
            verify(inView(item(1)))
            verify(!inView(item(6)))
            strip.activeTab = 6
            tryVerify(() => inView(item(6)))
            strip.activeTab = 1
            tryVerify(() => inView(item(1)))
            // As soon as it is added, and when the strip gets narrower.
            tabs.append({ tabId: 9, title: "New tab", loading: false })
            strip.activeTab = 9
            tryVerify(() => inView(item(9)))
            strip.width = 300
            tryVerify(() => inView(item(9)))
            tabs.move(8, 0, 1)
            tryVerify(() => inView(item(9)))
        }

        function test_titleChangeKeepsManualScroll() {
            area().scrollTo(200)
            const before = area().offset
            verify(before > 0)
            tabs.setProperty(0, "title", "A much longer title published by the page")
            waitForPolish(root.Window.window)
            wait(0)
            compare(area().offset, before)
        }

        // The scroll bar is there only when needed, and beside the tabs.
        function test_scrollBar() {
            const bars = () => Finder.all(strip, (item) => item instanceof ThinScrollBar)
            compare(bars().length, 1)
            verify(Finder.placeIn(bars()[0], strip).y >= strip.height)
            fill(2)
            waitForPolish(root.Window.window)
            compare(bars().length, 0)
        }

        function test_movingTabs() {
            strip.width = 900
            fill(4)
            waitForPolish(root.Window.window)
            const order = () => {
                const ids = []
                for (let row = 0; row < tabs.count; ++row)
                    ids.push(tabs.get(row).tabId)
                return ids.join("")
            }
            const move = (tabId, row) => {
                for (let from = 0; from < tabs.count; ++from) {
                    if (tabs.get(from).tabId === tabId)
                        return tabs.move(from, row, 1)
                }
            }
            strip.tabMoved.connect(move)
            const y = strip.height / 2
            mousePress(strip, 60, y)
            for (let x = 60; x <= 480; x += 12)
                mouseMove(strip, x, y)
            compare(order(), "2314")
            // The dragged tab is the one that counts now.
            verify(chosen.count > 0)
            compare(chosen.signalArguments[0][0], 1)
            for (let x = 480; x > -40; x -= 12)
                mouseMove(strip, x, y)
            compare(order(), "1234")
            mouseRelease(strip, -40, y)
            strip.tabMoved.disconnect(move)
        }

        // The tab that is shown shows its question itself.
        function test_askingTab() {
            fill(3)
            tabs.setProperty(1, "asking", true)
            tabs.setProperty(1, "loading", true)
            waitForPolish(root.Window.window)
            const glyphs = () => [1, 2, 3].map((id) => button(titles[id - 1]).glyph).join()
            compare(glyphs(), "globe,question,globe")
            compare(button(titles[1]).Accessible.description, "Asks you something")
            strip.activeTab = 2
            compare(glyphs(), "globe,loading,globe")
            tabs.setProperty(1, "asking", false)
            strip.activeTab = 1
            compare(glyphs(), "globe,loading,globe")
        }

        function test_closingTabs() {
            strip.activeTab = 8
            tryVerify(() => inView(item(8)))
            tabs.remove(0, 6)
            // No empty room is left behind.
            tryVerify(() => area().offset === 0)
            waitForPolish(root.Window.window)
            verify(inView(item(7)) && inView(item(8)))
        }

        function test_addStaysReachable() {
            for (const count of [0, 1, 4, 8]) {
                fill(count)
                waitForPolish(root.Window.window)
                const add = button("Add tab")
                verify(add.x >= 0 && add.x + add.width <= strip.width, count)
                mouseClick(add)
            }
            compare(added.count, 4)
        }

        function test_wheel() {
            mouseWheel(strip, 100, 18, 0, -120)
            tryVerify(() => area().offset > 0)
            for (let i = 0; i < 20; ++i)
                mouseWheel(strip, 100, 18, 0, -120)
            tryVerify(() => inView(item(8)))
            mouseClick(button("Mammals"))
            compare(chosen.signalArguments[0][0], 8)
            for (let i = 0; i < 20; ++i)
                mouseWheel(strip, 100, 18, 0, 120)
            tryVerify(() => area().offset === 0)
        }

        function test_dragging() {
            // With a finger; the mouse moves the tab.
            const finger = touchEvent(strip)
            finger.press(0, strip, 300, 18).commit()
            for (let x = 300; x >= 100; x -= 10)
                finger.move(0, strip, x, 18).commit()
            finger.release(0, strip, 100, 18).commit()
            tryVerify(() => area().offset > 50)
            compare(chosen.count, 0)
        }

        function test_keyboard() {
            button("Volcanoes").forceActiveFocus(Qt.TabFocusReason)
            for (let i = 0; i < titles.length; ++i) {
                verify(button(titles[i]).activeFocus, titles[i])
                verify(inView(item(i + 1)), titles[i])
                keyClick(Qt.Key_Tab)
                verify(button("Close " + titles[i]).activeFocus)
                keyClick(Qt.Key_Tab)
            }
            verify(button("Add tab").activeFocus)
            keyClick(Qt.Key_Backtab)
            verify(button("Close Mammals").activeFocus)
        }

        // Whole titles, and the room that is left goes between the tabs.
        function test_compact() {
            strip.compact = true
            strip.width = 629
            fill(4)
            tryVerify(() => strip.natural > 0)
            waitForPolish(root.Window.window)
            let end = 0
            for (let i = 1; i <= 4; ++i) {
                const text = Finder.all(item(i), (child) => child instanceof UiText)[0]
                verify(!text.truncated, text.text)
                const place = Finder.placeIn(item(i), strip)
                compare(place.x, end)
                end = place.x + place.width + strip.gap
            }
            verify(strip.gap > 4 && strip.gap <= 14)
            compare(button("Add tab").x, end)
            verify(end + 36 <= strip.width)
            const naturalWidth = strip.implicitWidth
            strip.width = naturalWidth - 20
            compare(strip.implicitWidth, naturalWidth)
        }

        function test_compactScrolls() {
            strip.compact = true
            strip.width = 400
            fill(8)
            tryVerify(() => strip.natural > 400)
            for (const tab of [8, 5, 1]) {
                strip.activeTab = tab
                tryVerify(() => inView(item(tab)), 5000, "tab " + tab)
            }
            const add = button("Add tab")
            verify(add.x + add.width <= strip.width)
            // One very long title does not take everything.
            tabs.setProperty(0, "title", "A very long title that goes on and on")
            tryCompare(item(1), "width", 184)
        }

        // Pressing a tab that is cut off chooses it.
        function test_cutOffTab() {
            const third = item(3)
            verify(!inView(third))
            mouseClick(strip, area().width - 40, 18)
            compare(chosen.count, 1)
            compare(chosen.signalArguments[0][0], 3)
        }
    }
}
