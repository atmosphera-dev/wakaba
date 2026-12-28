// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

Item {
    id: root

    width: 640
    height: 600

    // What had the keyboard before, somewhere deep in the window.
    FocusScope {
        FocusScope {
            FlatButton {
                id: other

                label: "Other"
            }
        }
    }
    MenuButton {
        id: button

        x: 590
        y: 6
        menu: AppMenu {
            id: menu

            property var wanted: []

            onNewTabRequested: wanted.push("New tab")
            onGuestWindowRequested: wanted.push("New guest window")
            onNoProfileWindowRequested: wanted.push("New no-profile window")
            onProfilesWindowRequested: wanted.push("Password profiles")
            onSourceToggled: wanted.push("source")
            onSettingsRequested: wanted.push("Settings")
            onAboutRequested: wanted.push("About Wakaba")
            onQuitRequested: {
                wanted.push("Quit")
                focusAtTheEnd = root.Window.activeFocusItem
            }

            property Item focusAtTheEnd: null
        }
    }

    TestCase {
        name: "AppMenu"
        when: windowShown

        readonly property var switches: ["canOpenTab", "canOpenGuestWindow",
                                         "canOpenNoProfileWindow", "canOpenProfilesWindow",
                                         "hasSource", "hasSettings"]
        readonly property MenuEntry currentEntry:
            (menu.contentItem as ListView).currentItem as MenuEntry

        function items(type) {
            const found = []
            for (let i = 0; i < menu.count; ++i) {
                const item = menu.itemAt(i)
                if (item instanceof type && item.offered)
                    found.push(item)
            }
            return found
        }
        function texts() {
            return items(MenuEntry).map((item) => item.text)
        }
        function entry(text) {
            return items(MenuEntry).find((item) => item.text === text)
        }
        function open() {
            mouseClick(button)
            tryVerify(() => menu.opened)
            // The entries get their places when they are drawn.
            waitForPolish(root.Window.window)
        }

        function init() {
            for (const name of switches)
                menu[name] = true
            menu.sourceShown = true
            menu.wanted = []
            other.forceActiveFocus()
            // Not on the button, which would show its tip.
            mouseMove(root, 10, 500)
        }
        function cleanup() {
            menu.close()
            tryVerify(() => !menu.visible)
        }

        function test_entries_data() {
            return [
                { tag: "everything", off: [], lines: 2,
                  texts: ["New tab", "New guest window", "New no-profile window",
                          "Password profiles", "Hide the source", "Settings", "About Wakaba", "Quit"] },
                { tag: "nothing special", off: switches, lines: 1, texts: ["About Wakaba", "Quit"] },
                { tag: "no-profile window with one page",
                  off: ["canOpenTab", "canOpenGuestWindow", "hasSettings", "canOpenProfilesWindow"], lines: 2,
                  texts: ["New no-profile window", "Hide the source", "About Wakaba", "Quit"] }
            ]
        }
        function test_entries(data) {
            for (const name of data.off)
                menu[name] = false
            open()
            compare(texts(), data.texts)
            compare(items(MenuLine).length, data.lines)
            // No gaps from hidden ones.
            tryCompare(menu.contentItem, "contentHeight",
                       data.texts.length * Theme.control + data.lines * 11)
        }

        function test_sourceEntrySaysWhatHappens() {
            open()
            verify(entry("Hide the source"))
            menu.sourceShown = false
            verify(entry("Show the source") && !entry("Hide the source"))
        }

        function test_choosing() {
            for (const text of ["New tab", "New guest window", "New no-profile window",
                                "Password profiles", "Hide the source", "Settings", "About Wakaba", "Quit"]) {
                open()
                mouseClick(entry(text))
                tryVerify(() => !menu.visible)
                compare(menu.wanted, [text === "Hide the source" ? "source" : text])
                menu.wanted = []
            }
        }

        // It is wanted once the menu is gone, so that the keyboard can go elsewhere.
        function test_wantedAfterClosing() {
            open()
            mouseClick(entry("Quit"))
            tryCompare(menu.wanted, "length", 1)
            compare(menu.focusAtTheEnd, button)
        }

        function test_nothingChosen() {
            open()
            mouseClick(entry("Quit"))
            tryCompare(menu.wanted, "length", 1)
            // What was chosen last time doesn't count again.
            open()
            keyClick(Qt.Key_Escape)
            tryVerify(() => !menu.visible)
            open()
            mouseClick(root, 10, 500)
            tryVerify(() => !menu.visible)
            compare(menu.wanted, ["Quit"])
        }

        function test_buttonClosesIt() {
            open()
            mouseClick(button)
            tryVerify(() => !menu.visible)
            wait(50)
            verify(!menu.visible)
            compare(menu.wanted, [])
        }

        function test_place() {
            open()
            const right = menu.contentItem.mapToItem(root, menu.contentItem.width, 0).x
                        + menu.rightPadding
            fuzzyCompare(right, button.x + button.width, 0.51)
            verify(menu.contentItem.mapToItem(root, 0, 0).y > button.y + button.height)
        }

        function test_keyboardAlone() {
            button.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            tryVerify(() => menu.opened)
            const reached = [currentEntry.text]
            for (let i = 1; i < texts().length; ++i) {
                keyClick(Qt.Key_Down)
                verify(currentEntry.activeFocus)
                reached.push(currentEntry.text)
            }
            compare(reached, texts())
            keyClick(Qt.Key_Return)
            tryVerify(() => !menu.visible)
            compare(menu.wanted, ["Quit"])
            verify(button.activeFocus)

            keyClick(Qt.Key_Space)
            tryVerify(() => menu.opened)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !menu.visible)
            verify(button.activeFocus)
            compare(menu.wanted, ["Quit"])
        }

        // Opened with a key from anywhere, it begins at what is there, and gives the
        // keyboard back.
        function test_openedFromElsewhere() {
            menu.canOpenTab = menu.canOpenGuestWindow = false
            menu.toggle(button, true)
            tryVerify(() => menu.opened)
            compare(currentEntry.text, "New no-profile window")
            keyClick(Qt.Key_Escape)
            tryVerify(() => !menu.visible)
            verify(other.activeFocus && !other.visualFocus)
            // The ring comes back, too.
            button.forceActiveFocus()
            other.forceActiveFocus(Qt.TabFocusReason)
            menu.toggle(button, true)
            tryVerify(() => menu.opened)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !menu.visible)
            verify(other.visualFocus)
        }

        function test_focusAlreadyReturned_data() {
            return [
                { tag: "tab", reason: Qt.TabFocusReason, marked: true },
                { tag: "backtab", reason: Qt.BacktabFocusReason, marked: true },
                { tag: "shortcut", reason: Qt.ShortcutFocusReason, marked: true },
                { tag: "mouse", reason: Qt.MouseFocusReason, marked: false }
            ]
        }
        function test_focusAlreadyReturned(data) {
            button.forceActiveFocus()
            other.forceActiveFocus(data.reason)
            compare(other.visualFocus, data.marked)
            menu.focusKeeper.note(root)
            button.forceActiveFocus()
            // A popup may return the keyboard before its closed handler runs.
            other.forceActiveFocus(Qt.OtherFocusReason)
            verify(other.activeFocus && !other.visualFocus)
            menu.focusKeeper.giveBack()
            verify(other.activeFocus)
            compare(other.visualFocus, data.marked)
            compare(menu.focusKeeper.keeper, null)
        }

        function test_names() {
            compare(button.Accessible.name, "Menu")
            compare(button.Accessible.role, Accessible.ButtonMenu)
            open()
            compare(menu.contentItem.Accessible.name, "Wakaba menu")
            compare(entry("Quit").Accessible.name, "Quit")
            compare(entry("Quit").Accessible.description, "Ctrl+Q")
        }
    }
}
