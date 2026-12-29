// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 146
    height: 560

    ListModel {
        id: profiles
    }
    ProfileColumn {
        id: column

        width: implicitWidth
        height: parent.height
        profiles: profiles
        selected: "one"
    }
    SignalSpy {
        id: chosen

        target: column
        signalName: "profileChosen"
    }

    TestCase {
        name: "ProfileColumn"
        when: windowShown

        readonly property var handles: ["one", "two", "three", "four", "five", "six", "seven"]

        function button(handle) {
            return Finder.all(column, (item) => item instanceof ProfileButton)
                         .find((item) => item.handle === handle)
        }
        function area() {
            return Finder.all(column, (item) => item instanceof ScrollArea
                          && item.Accessible.role === Accessible.List)[0]
        }
        function inView(thing) {
            const place = Finder.placeIn(thing, area())
            return place.y >= -0.51 && place.y + place.height <= area().height + 0.51
        }
        function fill(count) {
            profiles.clear()
            for (const handle of handles.slice(0, count))
                profiles.append({ handle: handle, locked: false, lockProgress: 0, picture: "" })
            waitForPolish(root.Window.window)
        }

        function init() {
            root.height = 560
            column.slim = false
            column.canLockAll = true
            column.selected = "one"
            fill(3)
            area().scrollTo(0)
            chosen.clear()
        }

        function test_highWindow() {
            root.height = 900
            waitForPolish(root.Window.window)
            compare(area().height, area().contentLength)
            for (const handle of handles.slice(0, 3))
                verify(inView(button(handle)))
        }

        function test_lockAllAvailability_data() {
            return [{ tag: "wide", slim: false }, { tag: "slim", slim: true }]
        }
        function test_lockAllAvailability(data) {
            column.slim = data.slim
            const lockAll = () => Finder.all(column, (item) => item instanceof FlatButton
                                                               && item.label === "Lock all")[0]
            verify(lockAll())
            column.canLockAll = false
            verify(!lockAll())
            column.canLockAll = true
            verify(lockAll())
        }

        function test_scrollBarSaysThereIsMore() {
            const bar = () => Finder.all(column, (item) => item instanceof ThinScrollBar)[0]
            verify(bar())
            const card = Finder.placeIn(button("one"), column)
            verify(Finder.placeIn(bar(), column).x >= card.x + card.width)
            root.height = 900
            waitForPolish(root.Window.window)
            verify(!bar())
        }

        // The keyboard is somewhere else than the chosen profile, and the window gets narrow.
        function test_focusStaysInView() {
            fill(7)
            column.selected = "seven"
            tryVerify(() => inView(button("seven")))
            button("one").forceActiveFocus(Qt.TabFocusReason)
            tryVerify(() => inView(button("one")))
            for (const slim of [true, false]) {
                column.slim = slim
                waitForPolish(root.Window.window)
                wait(50)
                verify(inView(button("one")))
            }
            // Without the keyboard there, the chosen one is shown.
            root.forceActiveFocus()
            column.slim = true
            tryVerify(() => inView(button("seven")))
        }

        function test_mouse_data() {
            return [{ tag: "three", count: 3, height: 560 }, { tag: "seven", count: 7, height: 560 },
                    { tag: "seven, very low", count: 7, height: 480 }]
        }
        function test_mouse(data) {
            root.height = data.height
            fill(data.count)
            const last = button(handles[data.count - 1])
            verify(!inView(last))
            tryVerify(() => {
                mouseWheel(area(), 60, 30, 0, -120)
                return Math.abs(area().offset + area().height - area().contentLength) < 1
            })
            verify(inView(last))
            // The first press after scrolling may only stop it.
            tryVerify(() => {
                mouseClick(area(), 60, area().height - 20)
                return chosen.count > 0
            })
            compare(chosen.signalArguments[0][0], last.handle)
        }

        function test_keyboard() {
            fill(7)
            button("one").forceActiveFocus(Qt.TabFocusReason)
            for (const handle of handles) {
                verify(button(handle).activeFocus, handle)
                verify(inView(button(handle)), handle)
                keyClick(Qt.Key_Return)
                compare(chosen.signalArguments.pop()[0], handle)
                keyClick(Qt.Key_Tab)
            }
            keyClick(Qt.Key_Backtab)
            for (const handle of handles.slice().reverse()) {
                verify(button(handle).activeFocus, handle)
                verify(inView(button(handle)), handle)
                keyClick(Qt.Key_Backtab)
            }
        }

        function test_selectedIsInView() {
            fill(7)
            column.selected = "six"
            tryVerify(() => inView(button("six")))
        }

        function test_replacedBeforeReveal() {
            fill(7)
            column.selected = "six"
            profiles.clear()
            column.selected = "two"
            fill(3)
            tryVerify(() => inView(button("two")))
        }

        // Pictures and locks only, but every profile still says who it is.
        function test_slim() {
            column.slim = true
            fill(7)
            profiles.setProperty(1, "locked", true)
            compare(column.width, 68)
            const two = button("two")
            compare([two.width, two.height], [54, 75])
            compare(Finder.all(two, (item) => item instanceof UiText).length, 0)
            compare(Finder.all(two, (item) => item instanceof Icon)[0].name, "lock")
            compare(two.Accessible.name, "two")
            compare(two.Accessible.description, "Locked")
            button("one").forceActiveFocus(Qt.TabFocusReason)
            for (const handle of handles) {
                verify(button(handle).activeFocus && inView(button(handle)), handle)
                keyClick(Qt.Key_Tab)
            }
        }

        // "Locked" is only said when it is true.
        function test_lockProgress_data() {
            const progress = ProfileButton.LockProgress
            return [{ tag: "done", progress: progress.Done, text: "Locked", icon: "lock" },
                    { tag: "working", progress: progress.Working, text: "Locking...", icon: "unlock" },
                    { tag: "failed", progress: progress.Failed, text: "Not locked yet", icon: "unlock" }]
        }
        function test_lockProgress(data) {
            fill(2)
            profiles.setProperty(1, "locked", true)
            profiles.setProperty(1, "lockProgress", data.progress)
            const two = button("two")
            compare(two.Accessible.description, data.text)
            compare(Finder.all(two, (item) => item instanceof Icon)[0].name, data.icon)
        }

        // Nothing under the profiles is pushed out.
        function test_restOfTheColumn() {
            fill(7)
            const last = Finder.all(column, (item) => item instanceof FlatButton
                                                      && item.text === "New no-profile window")[0]
            const place = Finder.placeIn(last, column)
            verify(place.y + place.height <= column.height)
        }
    }
}
