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

        anchors.right: parent.right
        anchors.rightMargin: 14
        y: 6
        menu: AppMenu {
            id: menu

            property var wanted: []

            onNewTabRequested: wanted.push("New tab")
            onNewWindowRequested: wanted.push("New window")
            onFindRequested: wanted.push("Find in page")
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

        readonly property var switches: ["canOpenTab", "canFind", "hasSource", "hasSettings"]
        readonly property MenuEntry currentEntry:
            (menu.contentItem as ListView).currentItem as MenuEntry
        property size originalWindowSize
        property size originalRootSize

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
        function viewportCases() {
            return [
                { tag: "640x400", width: 640, height: 400, overflows: false },
                { tag: "960x600", width: 960, height: 600, overflows: false },
                { tag: "480x320", width: 480, height: 320 },
                { tag: "628x370", width: 628, height: 370 },
                { tag: "900x560", width: 900, height: 560 },
                { tag: "shorter than menu", width: 640, height: 200, overflows: true }
            ]
        }
        function resizeViewport(width, height) {
            root.width = width
            root.height = height
            root.Window.window.width = width
            root.Window.window.height = height
            tryCompare(root.Window.window, "width", width)
            tryCompare(root.Window.window, "height", height)
            waitForPolish(root.Window.window)
        }
        function windowRect(item) {
            return item.mapToItem(root.Window.window.contentItem, 0, 0, item.width, item.height)
        }
        function containsRect(outer, inner) {
            return inner.width > 0 && inner.height > 0
                && inner.x >= outer.x - 0.51 && inner.y >= outer.y - 0.51
                && inner.x + inner.width <= outer.x + outer.width + 0.51
                && inner.y + inner.height <= outer.y + outer.height + 0.51
        }
        function fullyInViewport(item) {
            return item && containsRect(windowRect(menu.contentItem), windowRect(item))
        }
        function verifyMenuViewport(data) {
            const window = root.Window.window
            const screen = Qt.rect(0, 0, window.width, window.height)
            const list = menu.contentItem
            const popup = list.mapToItem(window.contentItem, -menu.leftPadding, -menu.topPadding,
                                         menu.width, menu.height)
            verify(containsRect(screen, popup), "The whole popup fits the test window")
            verify(containsRect(popup, windowRect(list)), "The content viewport fits the popup")
            fuzzyCompare(popup.y, button.y + button.height, 0.51)
            fuzzyCompare(popup.right, button.x + button.width, 0.51)
            if (data.overflows !== undefined)
                compare(list.contentHeight > list.height, data.overflows)
        }
        function openWithKeyboard() {
            button.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            tryVerify(() => menu.opened)
            waitForPolish(root.Window.window)
        }
        function wantedFor(text) {
            return text === "Hide the source" || text === "Show the source" ? "source" : text
        }

        function initTestCase() {
            compare(menu.canFind, false)
        }

        function init() {
            originalWindowSize = Qt.size(root.Window.window.width, root.Window.window.height)
            originalRootSize = Qt.size(root.width, root.height)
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
            resizeViewport(originalWindowSize.width, originalWindowSize.height)
            root.width = originalRootSize.width
            root.height = originalRootSize.height
            waitForPolish(root.Window.window)
        }

        function test_entries_data() {
            return [
                { tag: "everything", off: [], lines: 2,
                  texts: ["New tab", "New window", "Find in page", "Hide the source", "Settings", "About Wakaba", "Quit"] },
                { tag: "nothing special", off: switches, lines: 2, texts: ["New window", "About Wakaba", "Quit"] },
                { tag: "without find", off: ["canFind"], lines: 2,
                  texts: ["New tab", "New window", "Hide the source", "Settings", "About Wakaba", "Quit"] },
                { tag: "settings", off: ["hasSource"], lines: 2,
                  texts: ["New tab", "New window", "Find in page", "Settings", "About Wakaba", "Quit"] }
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
            for (const text of ["New tab", "New window", "Find in page", "Hide the source", "Settings", "About Wakaba", "Quit"]) {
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
            const edge = menu.contentItem.mapToItem(root, 0, 0).y - menu.topPadding
            fuzzyCompare(edge, button.y + button.height, 0.51)
            waitForRendering(menu.contentItem)
            const image = grabImage(root.Window.window.contentItem)
            for (const y of [edge - 1, edge, edge + 1])
                verify(Qt.colorEqual(image.pixel(button.x + button.width / 2, y), Theme.card))
        }

        function test_backgroundAfterSizeEnabled() {
            open()
            menu.close()
            tryVerify(() => !menu.visible)
            menu.canSizePage = true
            open()
            waitForPolish(root.Window.window)
            const quit = entry("Quit")
            const spot = quit.mapToItem(null, quit.width / 2, quit.height / 2)
            const image = grabImage(root.Window.window.contentItem)
            verify(Qt.colorEqual(image.pixel(spot.x, spot.y), Theme.card))
            menu.canSizePage = false
        }

        function test_findWithKeyboard() {
            openWithKeyboard()
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Down)
            compare(currentEntry.text, "Find in page")
            compare(currentEntry.keys, "Ctrl+F")
            verify(currentEntry.activeFocus)
            keyClick(Qt.Key_Return)
            tryVerify(() => !menu.visible)
            compare(menu.wanted, ["Find in page"])
            verify(button.activeFocus)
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
            compare(reached, ["New tab", "New window", "Find in page", "Hide the source",
                              "Settings", "About Wakaba", "Quit"])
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

        function test_viewportKeyboardReachability_data() {
            return viewportCases()
        }
        function test_viewportKeyboardReachability(data) {
            resizeViewport(data.width, data.height)
            const offered = texts()
            for (let target = 0; target < offered.length; ++target) {
                openWithKeyboard()
                verifyMenuViewport(data)
                for (let row = 0; row <= target; ++row) {
                    if (row > 0)
                        keyClick(Qt.Key_Down)
                    tryVerify(() => currentEntry && currentEntry.text === offered[row], 5000,
                              "Keyboard row " + row + ": expected " + offered[row]
                              + ", current " + (currentEntry ? currentEntry.text : "<none>"))
                    compare(menu.contentItem.currentIndex, menu.currentIndex,
                            "The native menu owns the selected row")
                    verify(currentEntry.activeFocus)
                    tryVerify(() => fullyInViewport(currentEntry), 5000,
                              "Keyboard reveals the entire " + offered[row] + " row")
                }
                keyClick(Qt.Key_Return)
                tryVerify(() => !menu.visible)
                compare(menu.wanted, [wantedFor(offered[target])])
                menu.wanted = []
            }
        }

        function test_viewportWheelReachability_data() {
            return viewportCases()
        }
        function test_viewportMouseEveryEntry_data() {
            return viewportCases()
        }
        function test_viewportMouseEveryEntry(data) {
            resizeViewport(data.width, data.height)
            const offered = texts()
            for (const text of offered) {
                openWithKeyboard()
                const target = entry(text)
                tryVerify(() => fullyInViewport(entry("New tab")))
                for (let attempt = 0; attempt < offered.length && !fullyInViewport(target); ++attempt) {
                    mouseWheel(menu.contentItem, menu.contentItem.width / 2,
                               menu.contentItem.height / 2, 0, -120)
                    tryCompare(menu.contentItem, "scrolling", false)
                }
                tryVerify(() => fullyInViewport(target), 5000, text)
                mouseClick(target)
                tryVerify(() => !menu.visible)
                compare(menu.wanted, [wantedFor(text)])
                menu.wanted = []
            }
        }
        function test_viewportWheelReachability(data) {
            resizeViewport(data.width, data.height)
            openWithKeyboard()
            verifyMenuViewport(data)
            const list = menu.contentItem
            const quit = entry("Quit")
            if (list.contentHeight > list.height) {
                // Start at the first row through the real keyboard path, not a contentY write.
                tryVerify(() => fullyInViewport(entry("New tab")))
                verify(!fullyInViewport(quit))
                const before = list.contentY
                mouseWheel(list, list.width / 2, list.height / 2, 0, -1200)
                tryVerify(() => list.contentY > before)
                tryVerify(() => fullyInViewport(quit), 5000, "The wheel reveals the whole Quit row")
            } else {
                // A fitting menu needs no wheel motion to expose any of its entries.
                for (const item of items(MenuEntry))
                    verify(fullyInViewport(item), item.text)
            }
            mouseClick(quit)
            tryVerify(() => !menu.visible)
            compare(menu.wanted, ["Quit"])
        }

        // Opened with a key from anywhere, it begins at what is there, and gives the
        // keyboard back.
        function test_openedFromElsewhere() {
            menu.canOpenTab = false
            menu.toggle(button, true)
            tryVerify(() => menu.opened)
            compare(currentEntry.text, "New window")
            compare(currentEntry.keys, "Ctrl+N")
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
