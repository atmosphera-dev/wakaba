// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 1440
    height: 900

    Component {
        id: browser

        FakeWindow {
            id: window

            anchors.fill: parent
            screen: "settings"
            property list<string> allowed
            property list<string> blocked
            property string sentence: "Any site can open in school."
            property string removed
            property bool fromAllowed
            property string submitted
            property bool accept: true
            settingsPage.sitesSummary: window.sentence

            settingsPage.siteLists: SiteSettings {
                handle: window.settingsPage.handle
                summary: window.sentence
                allowed: window.allowed
                blocked: window.blocked
                removedSite: window.removed
                removedFromAllowed: window.fromAllowed
                preview: (text, allowing) => text === "math homework"
                         ? { problem: "That is not a site. Try classroom.google.com." }
                         : { site: allowing ? "classroom.google.com" : "youtube.com" }
                add: (text, allowing) => {
                    window.submitted = text
                    if (window.accept) {
                        if (allowing)
                            window.allowed = ["classroom.google.com"]
                        else
                            window.blocked = ["youtube.com"]
                    }
                    return window.accept
                }
                onRemoveRequested: (site, allowing) => {
                    window.fromAllowed = allowing
                    window.removed = site
                    if (allowing)
                        window.allowed = window.allowed.filter(value => value !== site)
                    else
                        window.blocked = window.blocked.filter(value => value !== site)
                }
                onUndoRequested: {
                    if (window.fromAllowed)
                        window.allowed = window.allowed.concat([window.removed])
                    else
                        window.blocked = window.blocked.concat([window.removed])
                    window.removed = ""
                }
            }
        }
    }

    TestCase {
        name: "SiteSettings"
        when: windowShown

        property var window
        property var area

        function open(width, height, filled) {
            root.width = width
            root.height = height
            root.Window.window.width = width
            root.Window.window.height = height
            window = createTemporaryObject(browser, root)
            verify(window)
            // Qt 6.8 ignores lists among the initial properties.
            if (filled) {
                window.allowed = ["accounts.google.com", "classroom.google.com"]
                window.blocked = ["youtube.com", "tiktok.com", "facebook.com"]
                window.sentence = "Only these two sites open in school. Everything else stays closed."
            }
            window.settle()
            waitForPolish(root.Window.window)
            named("Sites for school").forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            waitForPolish(root.Window.window)
            area = Finder.all(window.settingsPage, item => item instanceof ScrollArea)[0]
        }
        function named(name) {
            const found = Finder.all(window.settingsPage, item => item.Accessible.name === name)
            verify(found.length > 0, name)
            return found[0]
        }
        function shown(item) {
            const rect = Finder.placeIn(item, area)
            return rect.top >= 0 && rect.bottom <= area.height && rect.left >= 0 && rect.right <= area.width
        }
        function focused(name) {
            const item = named(name)
            tryVerify(() => item.activeFocus && shown(item), 5000, name)
        }
        function test_lists_data() {
            const cases = []
            for (const width of [720, 1440])
                for (const filled of [false, true])
                    cases.push({ tag: width + (filled ? "-both" : "-empty"), width, filled })
            return cases
        }
        function test_lists(data) {
            open(data.width, 900, data.filled)
            const title = named("Sites for school")
            const top = Finder.placeIn(title, area).y
            area.scrollTo(top - 20)
            waitForPolish(root.Window.window)
            verify(shown(title))
            verify(shown(named(window.sentence)))
            const allowed = data.filled ? "Only these sites open." : "Add one site here and only sites on this list will open."
            verify(shown(named(allowed + " Pictures and videos they show from other sites still load.")))
            verify(shown(named("These sites stay closed. Nothing from them loads, not even inside other pages.")))
            verify(shown(named("Block site")))
            for (const site of window.allowed)
                verify(shown(named("Remove " + site + " from allowed sites")))
            for (const site of window.blocked)
                verify(shown(named("Remove " + site + " from blocked sites")))
            window.sentence = "A different sentence."
            named(window.sentence)
            window.settingsPage.handle = ""
            compare(Finder.all(window.settingsPage, item => item instanceof SiteSettings).length, 0)
        }

        function test_profileChange() {
            open(720, 900, false)
            named("Site to allow").text = "classroom.google.com"
            const typed = named("Site to block")
            typed.forceActiveFocus()
            for (const letter of "youtube.com")
                keyClick(letter)
            compare(typed.text, "youtube.com")
            verify(typed.canUndo)
            // Also what was deleted again.
            const deleted = named("Site to allow")
            deleted.forceActiveFocus()
            deleted.selectAll()
            keyClick("x")
            keyClick(Qt.Key_Backspace)
            compare(deleted.text, "")
            window.settingsPage.handle = "personal"
            named("Sites for personal").forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            compare(named("Site to allow").text, "")
            compare(named("Site to block").text, "")
            // Nor with Undo.
            verify(!named("Site to block").canUndo)
            verify(!named("Site to allow").canUndo)
        }

        function test_backKeepsDraftForThisProfile() {
            open(720, 900, false)
            named("Site to allow").text = "classroom.google.com"
            mouseClick(named("Back to profile settings"))
            waitForPolish(root.Window.window)
            const row = named("Sites for school")
            verify(row.activeFocus)
            compare(row.Accessible.description, window.sentence)
            window.sentence = "Only one site opens."
            compare(row.Accessible.description, window.sentence)
            keyClick(Qt.Key_Return)
            compare(named("Site to allow").text, "classroom.google.com")
        }

        function test_submit() {
            open(480, 320, false)
            const field = named("Site to allow")
            field.forceActiveFocus(Qt.TabFocusReason)
            field.text = "math homework"
            keyClick(Qt.Key_Return)
            focused("Site to allow")
            compare(window.submitted, "")
            compare(field.text, "math homework")
            tryVerify(() => shown(named("That is not a site. Try classroom.google.com.")))
            const pasted = "https://classroom.google.com/u/0/h"
            field.text = pasted
            tryVerify(() => shown(named("Only classroom.google.com will open.")))
            window.accept = false
            keyClick(Qt.Key_Tab)
            focused("Allow site")
            keyClick(Qt.Key_Space)
            compare(window.submitted, pasted)
            compare(field.text, pasted)
            window.accept = true
            keyClick(Qt.Key_Return)
            focused("Site to allow")
            compare(field.text, "")
            named("Remove classroom.google.com from allowed sites")
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Tab)
            focused("Site to block")
            named("Site to block").text = "youtube.com"
            tryVerify(() => shown(named("Block youtube.com.")))
            mouseClick(named("Block site"))
            named("Remove youtube.com from blocked sites")
        }

        function test_rows() {
            open(480, 320, true)
            focused("Back to profile settings")
            keyClick(Qt.Key_Tab)
            focused("Remove accounts.google.com from allowed sites")
            keyClick(Qt.Key_Down)
            focused("Remove classroom.google.com from allowed sites")
            keyClick(Qt.Key_Return)
            focused("Undo removal of classroom.google.com")
            compare(window.allowed.length, 1)
            keyClick(Qt.Key_Space)
            focused("Remove classroom.google.com from allowed sites")
            compare(window.allowed.length, 2)
            keyClick(Qt.Key_Tab)
            focused("Site to allow")
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Tab)
            focused("Remove youtube.com from blocked sites")
            keyClick(Qt.Key_End)
            focused("Remove facebook.com from blocked sites")
            keyClick(Qt.Key_Up)
            focused("Remove tiktok.com from blocked sites")
            keyClick(Qt.Key_Home)
            focused("Remove youtube.com from blocked sites")
            keyClick(Qt.Key_Space)
            focused("Undo removal of youtube.com")
            keyClick(Qt.Key_Return)
            focused("Remove youtube.com from blocked sites")
        }

        function test_longSite() {
            open(480, 320, false)
            const site = "a".repeat(60) + ".example.com"
            window.allowed = [site]
            const remove = named("Remove " + site + " from allowed sites")
            remove.forceActiveFocus(Qt.TabFocusReason)
            waitForPolish(root.Window.window)
            const text = Finder.all(window.settingsPage, item => item instanceof UiText && item.text === site)[0]
            verify(text.lineCount > 1 && !text.truncated)
            verify(shown(text) && shown(remove))
            keyClick(Qt.Key_Return)
            focused("Undo removal of " + site)
            keyClick(Qt.Key_Return)
            focused("Remove " + site + " from allowed sites")
        }
    }
}
