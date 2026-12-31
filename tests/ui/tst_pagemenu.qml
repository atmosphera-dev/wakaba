// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

Item {
    id: root

    width: 640
    height: 600

    PageMenu {
        id: menu

        property var wanted: []

        parent: root
        onShowSourceRequested: wanted.push("source")
        onOpenLinkRequested: (inNewWindow) => wanted.push(inNewWindow ? "window" : "tab")
        onCopyLinkRequested: wanted.push("copy link")
        onCopyPictureRequested: wanted.push("copy picture")
        onCopyRequested: wanted.push("copy")
        onPasteRequested: wanted.push("paste")
        onBackRequested: wanted.push("back")
        onForwardRequested: wanted.push("forward")
        onReloadRequested: wanted.push("reload")
    }

    TestCase {
        name: "PageMenu"
        when: windowShown

        function entries() {
            const found = []
            for (let i = 0; i < menu.count; ++i) {
                const item = menu.itemAt(i)
                if (item instanceof MenuEntry && item.offered)
                    found.push(item)
            }
            return found
        }
        function texts() {
            return entries().map((item) => item.text)
        }
        // What a screen reader gets.
        function nameOf(item) {
            return item.Accessible.name
        }
        function open(x = 100, y = 100) {
            menu.popup(root, x, y)
            tryVerify(() => menu.opened)
            // The entries get their places when they are drawn.
            waitForPolish(root.Window.window)
        }

        function init() {
            for (const name of ["canGoBack", "canGoForward", "hasLink", "canOpenLink",
                                "hasPicture", "canCopy", "takesText", "canPaste"])
                menu[name] = false
            menu.canReload = true
            menu.wanted = []
        }
        function cleanup() {
            menu.close()
            tryVerify(() => !menu.visible)
        }

        function test_entries_data() {
            const always = ["Back", "Forward", "Reload"]
            return [
                { tag: "nothing special", set: [], more: [] },
                { tag: "link", set: ["hasLink"], more: ["Copy link"] },
                { tag: "link with tabs", set: ["hasLink", "canOpenLink"],
                  more: ["Open in new tab", "Copy link"] },
                { tag: "tabs without a link", set: ["canOpenLink"], more: [] },
                { tag: "picture", set: ["hasPicture"], more: ["Copy picture"] },
                { tag: "text", set: ["canCopy"], more: ["Copy"] },
                { tag: "field", set: ["takesText"], more: ["Paste"] },
                { tag: "everything", set: ["hasLink", "canOpenLink", "hasPicture", "canCopy",
                                           "takesText"],
                  more: ["Open in new tab", "Copy link", "Copy picture", "Copy", "Paste"] }
            ].map((row) => Object.assign(row, { all: ["Show in source", ...row.more, ...always] }))
        }
        function test_entries(data) {
            for (const name of data.set)
                menu[name] = true
            open()
            compare(texts(), data.all)
            // No gaps from hidden ones.
            const list = menu.contentItem
            tryCompare(list, "contentHeight",
                       entries().length * Theme.control + (data.more.length > 0 ? 22 : 11))
            tryCompare(menu, "height", list.contentHeight + 2 * menu.padding)
        }

        function test_choosing() {
            menu.canPaste = menu.takesText = true
            for (const [text, wanted] of [["Show in source", "source"], ["Paste", "paste"],
                                          ["Reload", "reload"]]) {
                open()
                mouseClick(entries().find((item) => item.text === text))
                tryVerify(() => !menu.visible)
                compare(menu.wanted, [wanted])
                menu.wanted = []
            }
        }

        // The menu stays open while Alt changes what the entry says and does.
        function test_altOpensAWindow() {
            menu.hasLink = menu.canOpenLink = true
            open()
            const entry = entries()[1]
            compare(nameOf(entry), "Open in new tab")
            keyPress(Qt.Key_Alt)
            compare(nameOf(entry), "Open in new window")
            verify(menu.opened)
            keyRelease(Qt.Key_Alt)
            compare(nameOf(entry), "Open in new tab")
            verify(menu.opened)
            mouseClick(entry)
            tryVerify(() => !menu.visible)
            compare(menu.wanted, ["tab"])

            // With the mouse and with the keyboard.
            menu.wanted = []
            open()
            keyPress(Qt.Key_Alt)
            mouseClick(entry, 20, 10, Qt.LeftButton, Qt.AltModifier)
            tryVerify(() => !menu.visible)
            keyRelease(Qt.Key_Alt)
            open()
            compare(entry.text, "Open in new tab")
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Down)
            keyPress(Qt.Key_Alt)
            keyClick(Qt.Key_Return, Qt.AltModifier)
            tryVerify(() => !menu.visible)
            keyRelease(Qt.Key_Alt)
            compare(menu.wanted, ["window", "window"])
        }

        function test_altBeforeTheMenu() {
            menu.hasLink = menu.canOpenLink = true
            keyPress(Qt.Key_Alt, Qt.AltModifier)
            open()
            compare(entries()[1].text, "Open in new window")
            keyRelease(Qt.Key_Alt)
            compare(entries()[1].text, "Open in new tab")
        }

        function test_whatCannotBeDone() {
            menu.takesText = true
            open()
            for (const text of ["Paste", "Back", "Forward"])
                verify(!entries().find((item) => item.text === text).enabled, text)
            mouseClick(entries().find((item) => item.text === "Back"))
            compare(menu.wanted, [])
        }

        function test_keyboard() {
            open()
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Return)
            tryVerify(() => !menu.visible)
            compare(menu.wanted, ["source"])
            open()
            keyClick(Qt.Key_Escape)
            tryVerify(() => !menu.visible)
            compare(menu.wanted, ["source"])
        }

        // The keyboard comes to every entry that is there, and to nothing else.
        function test_keyboardPassesWhatIsNotOffered() {
            menu.hasPicture = menu.canGoBack = menu.canGoForward = true
            open()
            const reached = []
            for (let i = 0; i < entries().length; ++i) {
                keyClick(Qt.Key_Down)
                verify(menu.contentItem.currentItem.activeFocus)
                reached.push(menu.contentItem.currentItem.text)
            }
            compare(reached, texts())
        }

        function test_staysInTheWindow() {
            open(635, 595)
            verify(menu.x + menu.width <= root.width)
            verify(menu.y + menu.height <= root.height)
        }
    }
}
