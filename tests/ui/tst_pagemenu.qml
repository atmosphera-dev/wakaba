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
        onOpenLinkRequested: wanted.push("open")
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
        function open(x = 100, y = 100) {
            menu.popup(root, x, y)
            tryVerify(() => menu.opened)
        }

        function init() {
            for (const name of ["canGoBack", "canGoForward", "hasLink", "canOpenTab",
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
                { tag: "link with tabs", set: ["hasLink", "canOpenTab"],
                  more: ["Open link in a new tab", "Copy link"] },
                { tag: "tabs without a link", set: ["canOpenTab"], more: [] },
                { tag: "picture", set: ["hasPicture"], more: ["Copy picture"] },
                { tag: "text", set: ["canCopy"], more: ["Copy"] },
                { tag: "field", set: ["takesText"], more: ["Paste"] },
                { tag: "everything", set: ["hasLink", "canOpenTab", "hasPicture", "canCopy",
                                           "takesText"],
                  more: ["Open link in a new tab", "Copy link", "Copy picture", "Copy", "Paste"] }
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
