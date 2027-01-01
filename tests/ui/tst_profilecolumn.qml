// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 300
    height: 560

    ListModel {
        id: passwords
    }
    ProfileEntries {
        id: choices

        profiles: passwords
        selectedProfile: "one"
    }
    ProfileColumn {
        id: column

        width: implicitWidth
        height: parent.height
        entries: choices.list
    }
    SignalSpy {
        id: chosen

        target: column
        signalName: "chosen"
    }

    TestCase {
        name: "ProfileColumn"
        when: windowShown

        readonly property var handles: ["one", "two", "three", "four", "five", "six", "seven"]
        readonly property ListModel profiles: passwords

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
            column.canLockAll = true
            column.alternatePlace = false
            choices.kind = Theme.WindowKind.Profiles
            choices.guestIcon = Theme.defaultIcon(Theme.WindowKind.Guest)
            choices.noProfileIcon = Theme.defaultIcon(Theme.WindowKind.NoProfile)
            choices.selectedProfile = "one"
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
            return [{ tag: "wide", width: 1440 }, { tag: "slim", width: 720 }]
        }
        function test_lockAllAvailability(data) {
            root.width = data.width
            const lockAll = () => Finder.all(column, (item) => item instanceof FlatButton
                                                               && item.label === "Lock all")[0]
            verify(lockAll().enabled)
            column.canLockAll = false
            verify(!lockAll().enabled)
            compare(lockAll().shownInk, Theme.dimInk)
            column.canLockAll = true
            verify(lockAll().enabled)
            profiles.clear()
            verify(!lockAll())
        }

        function test_profilesFadeAtBothEdges() {
            root.height = 420
            fill(7)
            choices.selectedProfile = "four"
            const tile = button("four")
            tryVerify(() => tile.selected && inView(tile))
            const view = area()
            const middle = Finder.centerY(tile, view) + view.offset
            // Sample the middle of the selection border, outside the transparent gap.
            const sample = () => grabImage(root).pixel(Finder.placeIn(tile, root).x + 1,
                                                      Finder.centerY(tile, root))
            const distance = color => Math.abs(color.r - column.color.r)
                                    + Math.abs(color.g - column.color.g)
                                    + Math.abs(color.b - column.color.b)
            view.scrollTo(middle - Math.floor(view.height / 2))
            const full = distance(sample())
            verify(full > 0)
            for (const y of [view.height - 6, 6]) {
                view.scrollTo(middle - y)
                const faded = distance(sample())
                verify(faded > 0 && faded < full / 2, "fade at " + y)
            }
            tile.forceActiveFocus(Qt.TabFocusReason)
            tryVerify(() => inView(tile))
            verify(distance(sample()) >= full * 0.95)
        }

        function test_scrollBarSaysThereIsMore() {
            fill(7)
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
            choices.selectedProfile = "seven"
            tryVerify(() => inView(button("seven")))
            button("one").forceActiveFocus(Qt.TabFocusReason)
            tryVerify(() => inView(button("one")))
            for (const height of [480, 560]) {
                root.height = height
                waitForPolish(root.Window.window)
                wait(50)
                verify(inView(button("one")))
            }
            // Without the keyboard there, the chosen one is shown.
            root.forceActiveFocus()
            root.height = 480
            tryVerify(() => inView(button("seven")))
        }

        function test_mouse_data() {
            return [{ tag: "three", count: 3, height: 360 }, { tag: "seven", count: 7, height: 560 },
                    { tag: "seven, very low", count: 7, height: 480 }]
        }
        function test_mouse(data) {
            root.height = data.height
            fill(data.count)
            area().scrollTo(0)
            const last = button(handles[data.count - 1])
            verify(!inView(last))
            tryVerify(() => {
                mouseWheel(area(), area().width / 2, 30, 0, -120)
                return Math.abs(area().offset + area().height - area().contentLength) < 1
            })
            verify(inView(last))
            // The first press after scrolling may only stop it.
            tryVerify(() => {
                mouseClick(area(), area().width / 2, area().height - 20)
                return chosen.count > 0
            })
            compare(Array.from(chosen.signalArguments[0]), [Theme.WindowKind.Profiles, last.handle])
        }

        function test_keyboard() {
            fill(7)
            button("one").forceActiveFocus(Qt.TabFocusReason)
            for (const handle of handles) {
                verify(button(handle).activeFocus, handle)
                verify(inView(button(handle)), handle)
                keyClick(Qt.Key_Return)
                compare(Array.from(chosen.signalArguments.pop()), [Theme.WindowKind.Profiles, handle])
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
            choices.selectedProfile = "six"
            tryVerify(() => inView(button("six")))
        }

        function test_replacedBeforeReveal() {
            fill(7)
            choices.selectedProfile = "six"
            profiles.clear()
            choices.selectedProfile = "two"
            fill(3)
            tryVerify(() => inView(button("two")))
        }

        function test_selection() {
            const tile = button("two")
            const bounds = Finder.placeIn(tile.contentItem, column)
            choices.selectedProfile = "two"
            tile.forceActiveFocus(Qt.TabFocusReason)
            waitForPolish(root.Window.window)
            compare(Finder.placeIn(tile.contentItem, column), bounds)
            const ring = Finder.all(tile, it => it instanceof FocusRing)[0]
            verify(ring.visible && ring.width > tile.width)
            const image = grabImage(column)
            const at = Finder.placeIn(tile, column)
            const edge = x => image.pixel(at.x + x, at.y + tile.height / 2)
            compare(edge(-4), Theme.focus)
            compare(edge(-1), Theme.focusGap)
            compare(edge(1), column.selectedBorder)
            compare(edge(4), column.color)
            mousePress(tile)
            verify(tile.pressed)
            compare(tile.background.color.a, 0)
            compare(tile.background.border.color, column.selectedBorder)
            compare(Finder.placeIn(tile.contentItem, column), bounds)
            mouseRelease(tile)
        }

        // Pictures and locks only, but every profile still says who it is.
        function test_slim() {
            fill(7)
            profiles.setProperty(1, "locked", true)
            compare(column.width, 68)
            const two = button("two")
            compare([two.width, two.height], [54, 54])
            compare([two.contentItem.width, two.contentItem.height], [42, 42])
            compare(two.contentItem.opacity, 1)
            verify(two.contentItem.grayscale)
            verify(!button("one").contentItem.grayscale)
            compare(button("one").contentItem.opacity, 1)
            compare(Finder.all(button("one"), item => item instanceof Icon || item instanceof ProfileLock).length, 0)
            compare(Finder.all(two, (item) => item instanceof UiText).length, 0)
            const overlay = Finder.all(two, item => item instanceof ProfileLock)[0]
            compare(overlay.height, 26)
            verify(overlay.z > two.contentItem.z)
            verify(overlay.x >= two.width / 2 && overlay.y > two.contentItem.y)
            verify(overlay.x + overlay.width <= two.width && overlay.y + overlay.height <= two.height)
            compare(two.Accessible.name, "two")
            compare(two.Accessible.description, "Locked")
            compare(two.tip, "two, locked")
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
                    { tag: "failed", progress: progress.Failed, text: "Not locked yet", icon: "alert" }]
        }
        function test_lockProgress(data) {
            fill(2)
            profiles.setProperty(1, "locked", true)
            profiles.setProperty(1, "lockProgress", data.progress)
            const two = button("two")
            compare(two.Accessible.description, data.text)
            const marks = Finder.all(two, item => item instanceof Icon || item instanceof ProfileLock)
            compare(marks.length, 1)
            compare(marks[0] instanceof ProfileLock ? "lock" : marks[0].name, data.icon)
            if (data.progress === ProfileButton.LockProgress.Failed) {
                compare(two.tip, "two, not locked yet")
                compare(two.contentItem.opacity, 1)
                verify(marks[0].width < two.contentItem.width / 2)
            }
        }

        function test_modesAndSelection() {
            const names = () => Finder.all(column, item => item instanceof ProfileButton)
                                     .map(item => item.handle)
            compare(names(), ["one", "two", "three", "No profile"])
            verify(button("one").selected)
            choices.selectedProfile = "two"
            verify(button("two").selected && !button("one").selected)
            const tile = button("No profile")
            compare(tile.tip, "No profile. Hold Alt for Guest")
            tile.forceActiveFocus(Qt.TabFocusReason)
            column.alternatePlace = true
            compare(button("Guest"), tile)
            verify(tile.activeFocus)
            compare(tile.Accessible.description, "Release Alt for No profile")
            keyClick(Qt.Key_Return, Qt.AltModifier)
            compare(Array.from(chosen.signalArguments.pop()), [Theme.WindowKind.Guest, "Guest"])
            choices.kind = Theme.WindowKind.Guest
            mouseClick(button("No profile"))
            compare(Array.from(chosen.signalArguments.pop()), [Theme.WindowKind.NoProfile, "No profile"])
            column.alternatePlace = false
            verify(button("Guest").selected)
            compare(tile.tip, "Guest. Hold Alt for No profile")
            column.alternatePlace = true
            keyClick(Qt.Key_Space, Qt.AltModifier)
            compare(Array.from(chosen.signalArguments.pop()), [Theme.WindowKind.NoProfile, "No profile"])
        }

        function test_pinnedPlace() {
            root.height = 420
            fill(7)
            const tile = button("No profile")
            const at = Finder.placeIn(tile, column)
            verify(at.y > Finder.placeIn(area(), column).bottom)
            area().scrollTo(area().contentLength)
            column.alternatePlace = true
            waitForPolish(root.Window.window)
            compare(Finder.placeIn(button("Guest"), column), at)
            const lock = Finder.all(column, it => it instanceof FlatButton && it.label === "Lock all")[0]
            verify(at.bottom < Finder.placeIn(lock, column).y)
        }

        function test_otherPlaceAction() {
            choices.noProfileIcon = "rainbow"
            choices.guestIcon = "waving-hand"
            const tile = button("No profile")
            compare(tile.picture, ProfileIcons.picture("rainbow", 42))
            tile.Accessible.toggleAction()
            compare(Array.from(chosen.signalArguments.pop()), [Theme.WindowKind.Guest, "Guest"])
            choices.kind = Theme.WindowKind.Guest
            compare(tile.picture, ProfileIcons.picture("waving-hand", 42))
            tile.Accessible.toggleAction()
            compare(Array.from(chosen.signalArguments.pop()), [Theme.WindowKind.NoProfile, "No profile"])
        }

        function test_tip() {
            const two = button("two")
            const tip = () => Finder.all(root.Window.window.contentItem,
                                          item => item instanceof UiText && item.text === two.tip)
            two.forceActiveFocus(Qt.TabFocusReason)
            tryVerify(() => tip().length === 1)
            verify(Finder.placeIn(tip()[0], two).x > two.width)
            fuzzyCompare(Finder.centerY(tip()[0], two), two.height / 2, 0.51)
            profiles.setProperty(1, "locked", true)
            verify(two.activeFocus)
            compare(two.tip, "two, locked")
            root.forceActiveFocus()
            mouseMove(two)
            tryVerify(() => tip().length === 1)
            fuzzyCompare(Finder.centerY(tip()[0], two), two.height / 2, 0.51)
        }

        // Nothing under the profiles is pushed out.
        function test_restOfTheColumn() {
            fill(7)
            const last = Finder.all(column, (item) => item instanceof FlatButton
                                                      && item.label === "Lock all")[0]
            const place = Finder.placeIn(last, column)
            verify(place.y + place.height <= column.height)
        }
    }
}
