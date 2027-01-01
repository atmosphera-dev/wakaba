// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 640
    height: 600

    MouseArea {
        id: page

        property int presses: 0
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: ++presses
    }

    PageMenu {
        id: menu

        property var wanted: []

        parent: root
        onShowSourceRequested: wanted.push("source")
        onOpenLinkRequested: (inNewWindow) => wanted.push(inNewWindow ? "window" : "tab")
        onOpenInPlaceRequested: (kind, name, inNewWindow) => wanted.push([kind, name, inNewWindow])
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
        function descriptionOf(item) {
            return item.Accessible.description
        }
        function open(x = 100, y = 100) {
            menu.popup(root, x, y)
            tryVerify(() => menu.opened)
            // The entries get their places when they are drawn.
            waitForPolish(root.Window.window)
        }

        function init() {
            mouseMove(root, 4, 4)
            for (const name of ["canGoBack", "canGoForward", "hasLink", "canOpenLink",
                                "hasPicture", "canCopy", "takesText", "canPaste"])
                menu[name] = false
            menu.canReload = true
            menu.places = []
            menu.wanted = []
            page.presses = 0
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

        function place(kind, name, icon, locked = false) {
            return { kind, name, locked, picture: ProfileIcons.picture(icon, Theme.profilePicture),
                     lockProgress: ProfileButton.LockProgress.Done, selected: false }
        }
        function offerPlaces() {
            menu.hasLink = menu.canOpenLink = true
            menu.places = [place(Theme.WindowKind.Guest, "Guest", "waving-hand"),
                           place(Theme.WindowKind.Profiles, "home", "home"),
                           place(Theme.WindowKind.Profiles, "school", "open-book", true)]
        }
        function placesEntry() {
            return entries().find((item) => item.subMenu)
        }
        function openPlaces() {
            const list = placesEntry().subMenu
            mouseClick(placesEntry())
            tryVerify(() => list.opened)
            waitForPolish(root.Window.window)
            return list
        }
        function placesIn(list) {
            const found = []
            for (let i = 0; i < list.count; ++i)
                found.push(list.itemAt(i))
            return found
        }
        function center(item) {
            return item.mapToItem(root, item.width / 2, item.height / 2)
        }
        function pointAtProfiles(left) {
            menu.hasLink = menu.canOpenLink = true
            menu.places = Array.from({ length: 8 }, (_, i) =>
                place(Theme.WindowKind.Profiles, "profile " + i, "home"))
            open(left ? 600 : 30, 80)
            const entry = placesEntry()
            const list = entry.subMenu
            const start = center(entry)
            mouseMove(root, start.x, start.y)
            tryVerify(() => list.opened)
            waitForPolish(root.Window.window)
            compare(center(list.itemAt(0)).x < start.x, left)
            return list
        }
        function test_diagonal_data() {
            const rows = []
            for (const left of [false, true])
                for (const slow of [false, true])
                    for (let i = 0; i < 8; ++i)
                        rows.push({ tag: `${left ? "left" : "right"}-${slow ? "slow" : "fast"}-${i}`,
                                    left, slow, i })
            return rows
        }
        function test_diagonal(data) {
            const list = pointAtProfiles(data.left)
            const start = center(placesEntry())
            const end = center(list.itemAt(data.i))
            const steps = data.slow ? 40 : 10
            for (let i = 1; i <= steps; ++i) {
                mouseMove(root, start.x + (end.x - start.x) * i / steps,
                          start.y + (end.y - start.y) * i / steps, data.slow ? 20 : 2)
                verify(list.opened, "lost the list at step " + i)
            }
            mouseClick(root, end.x, end.y)
            tryVerify(() => !menu.visible && !list.visible)
            compare(menu.wanted, [[Theme.WindowKind.Profiles, "profile " + data.i, false]])
            compare(page.presses, 0)
        }
        function test_restOnCopyLink() {
            const list = pointAtProfiles(false)
            const copy = entries().find(item => item.text === "Copy link")
            mouseMove(copy, copy.width * 0.7, copy.height / 2)
            verify(list.opened)
            tryVerify(() => !list.visible && copy.highlighted)
        }
        function test_turnAway() {
            const list = pointAtProfiles(false)
            const copy = entries().find(item => item.text === "Copy link")
            mouseMove(copy, copy.width * 0.7, copy.height / 2)
            verify(list.opened)
            mouseMove(copy, copy.width * 0.3, copy.height / 2)
            verify(!list.visible && copy.highlighted)
        }
        function test_chooseWhileCrossing() {
            const list = pointAtProfiles(true)
            const copy = entries().find(item => item.text === "Copy link")
            mouseMove(copy, copy.width * 0.3, copy.height / 2)
            verify(list.opened)
            mouseClick(copy, copy.width * 0.3, copy.height / 2)
            tryVerify(() => !menu.visible && !list.visible)
            compare(menu.wanted, ["copy link"])
            compare(page.presses, 0)
        }
        function test_downToReload() {
            const list = pointAtProfiles(true)
            for (const text of ["Copy link", "Reload"]) {
                const entry = entries().find(item => item.text === text)
                mouseMove(entry, entry.width / 2, entry.height / 2)
                verify(entry.highlighted)
                verify(!list.visible)
            }
        }
        function test_dismiss_data() {
            return [{ tag: "menu", sub: false }, { tag: "submenu", sub: true }]
        }
        function test_dismiss(data) {
            if (data.sub)
                pointAtProfiles(false)
            else
                open()
            mouseClick(root, 620, 570)
            tryVerify(() => !menu.visible)
            compare(page.presses, 0)
            mouseClick(root, 620, 570)
            compare(page.presses, 1)
        }
        function test_places() {
            offerPlaces()
            open()
            compare(texts().slice(0, 4), ["Show in source", "Open in new tab", "Open in profile...",
                                          "Copy link"])
            const list = openPlaces()
            verify(menu.opened)
            const shown = placesIn(list)
            compare(shown.map((item) => item.text), ["Guest", "home", "school"])
            compare(shown.map((item) => item.locked), [false, false, true])
            compare(shown.map(item => Finder.all(item, it => it instanceof RoundedPicture)[0].grayscale),
                    [false, false, true])
            compare(shown.map((item) => Finder.all(item, (one) => one instanceof ProfileLock && one.visible).length),
                    [0, 0, 1])
            tryCompare(list, "height", 3 * Theme.control + 2 * list.padding)
            // Beside the menu, inside the window.
            waitForPolish(root.Window.window)
            const entry = Finder.placeIn(placesEntry(), root)
            const first = Finder.placeIn(shown[0], root)
            verify(first.x >= entry.x + entry.width, "at " + first.x + ", the entry ends at " + (entry.x + entry.width))
            verify(first.x + first.width <= root.width)
            fuzzyCompare(first.y, entry.y, list.padding)
            mouseClick(shown[2])
            tryVerify(() => !menu.visible && !list.visible)
            compare(menu.wanted, [[Theme.WindowKind.Profiles, "school", false]])
        }
        function test_placesWithTheKeyboard() {
            offerPlaces()
            open()
            const list = placesEntry().subMenu
            for (let i = 0; i < 3; ++i)
                keyClick(Qt.Key_Down)
            verify(placesEntry().activeFocus)
            for (const [opens, closes] of [[Qt.Key_Right, Qt.Key_Left], [Qt.Key_Return, Qt.Key_Escape]]) {
                keyClick(opens)
                tryVerify(() => list.opened)
                verify(list.itemAt(0).activeFocus)
                keyClick(closes)
                tryVerify(() => !list.visible)
                verify(menu.opened)
                verify(placesEntry().activeFocus)
            }
            keyClick(Qt.Key_Right)
            tryVerify(() => list.opened)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Return)
            tryVerify(() => !menu.visible)
            compare(menu.wanted, [[Theme.WindowKind.Profiles, "home", false]])
        }
        // What a screen reader says changes, too.
        function test_altOpensAPlaceInAWindow() {
            offerPlaces()
            open()
            const entry = placesEntry()
            const list = openPlaces()
            const said = (item) => [nameOf(item), descriptionOf(item)]
            compare(said(entry), ["Open in profile...", ""])
            compare(said(list.itemAt(1)), ["home", ""])
            compare(said(list.itemAt(2)), ["school", "Locked"])
            keyPress(Qt.Key_Alt)
            verify(list.opened)
            compare(said(entry), ["New window in profile...", ""])
            verify(!Finder.all(entry, (item) => item.truncated === true).length)
            compare(said(list.itemAt(1)), ["home", "New window"])
            compare(said(list.itemAt(2)), ["school", "Locked, New window"])
            keyRelease(Qt.Key_Alt)
            compare(said(entry), ["Open in profile...", ""])
            keyPress(Qt.Key_Alt)
            mouseClick(list.itemAt(1), 20, 10, Qt.LeftButton, Qt.AltModifier)
            tryVerify(() => !menu.visible)
            keyRelease(Qt.Key_Alt)
            compare(menu.wanted, [[Theme.WindowKind.Profiles, "home", true]])
        }
        function test_noOtherPlace() {
            offerPlaces()
            menu.places = []
            open()
            compare(texts().slice(0, 3), ["Show in source", "Open in new tab", "Copy link"])
        }
        // A profile was made or locked by itself since the menu was used last.
        function test_placesChange() {
            offerPlaces()
            open()
            menu.close()
            menu.places = [place(Theme.WindowKind.NoProfile, "No profile", "rainbow"), ...menu.places.slice(1)]
            open()
            const list = openPlaces()
            compare(placesIn(list).map((item) => item.text), ["No profile", "home", "school"])
        }
        function test_manyPlaces() {
            menu.hasLink = menu.canOpenLink = true
            menu.places = Array.from({ length: 40 }, (_, i) => place(Theme.WindowKind.Profiles, "p" + i, "home"))
            open()
            const list = openPlaces()
            const top = list.contentItem.mapToItem(root, 0, 0).y
            verify(top >= 0 && top + list.contentItem.height <= root.height)
            keyClick(Qt.Key_Up)
            for (let i = 0; i < 39; ++i)
                keyClick(Qt.Key_Down)
            const last = list.itemAt(39)
            verify(last.activeFocus)
            tryVerify(() => last.mapToItem(root, 0, last.height).y <= top + list.contentItem.height + 1)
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
