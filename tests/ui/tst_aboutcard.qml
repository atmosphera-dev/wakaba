// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 900
    height: 560

    // What had the keyboard before, somewhere deep in the window.
    FocusScope {
        FocusScope {
            TextInput {
                id: other

                width: 100
                height: 30
            }
        }
    }
    AboutCard {
        id: about

        facts: [{ name: "Commit", value: "9ec46c4" }, { name: "Alloy", value: "0.2.0" }]
        licenses: [{ name: "Wakaba", license: "GPL-3.0-or-later" },
                   { name: "Alloy", license: "LGPL-3.0-or-later" }]
        licenseTextOf: (index) => ["one ", "two "][index].repeat(9000)
    }

    TestCase {
        name: "AboutCard"
        when: windowShown

        function shown(matches) {
            return Finder.all(about.contentItem, matches)
        }
        function button(name) {
            const found = shown((item) => item instanceof FlatButton && item.Accessible.name === name)
            compare(found.length, 1, name)
            return found[0]
        }
        function texts() {
            return shown((item) => item instanceof UiText).map((item) => item.text)
        }
        function scroller() {
            return shown((item) => item instanceof Flickable)[0]
        }
        function press(name) {
            waitForPolish(root.Window.window)
            mouseClick(button(name))
        }

        function init() {
            other.forceActiveFocus()
            about.show(false)
            tryVerify(() => about.opened)
        }
        function cleanup() {
            about.close()
            tryVerify(() => !about.visible)
            verify(other.activeFocus)
        }

        function test_facts() {
            const logo = shown(item => item instanceof Brand)[0]
            compare(logo.status, Image.Ready)
            compare(logo.source.toString(), "qrc:/logo/wakaba_lockup.svg")
            for (const text of ["Commit", "9ec46c4", "Alloy", "0.2.0"])
                verify(texts().includes(text), text)
            const names = shown((item) => item.Accessible.role === Accessible.StaticText)
                          .map((item) => item.Accessible.name)
            verify(names.includes("Wakaba"), names.join())
            verify(texts().includes("A privacy focused browser for learning how the web and browsers work"))
            const notice = "The logo and the profile icons have their own license: non-commercial use only."
            verify(names.some(name => name.includes(notice)))
            verify(names.includes("Commit: 9ec46c4"), names.join())
            verify(!scroller())
        }

        function test_licenses() {
            press("Licenses")
            verify(texts().includes("GPL-3.0-or-later"))
            verify(scroller().Accessible.name.startsWith("one"))
            press("Alloy")
            verify(texts().includes("LGPL-3.0-or-later"))
            verify(scroller().Accessible.name.startsWith("two"))
            press("Back")
            verify(texts().includes("9ec46c4"))
        }

        // It always begins at the front.
        function test_openedAgain() {
            press("Licenses")
            press("Close")
            tryVerify(() => !about.visible)
            about.show(true)
            tryVerify(() => about.opened)
            verify(texts().includes("9ec46c4"))
            // For the keyboard it is marked where it is.
            verify(button("Close").visualFocus)
        }

        function test_staysInTheWindow() {
            for (const name of ["", "Licenses"]) {
                if (name)
                    press(name)
                waitForPolish(root.Window.window)
                verify(about.x >= 0 && about.x + about.width <= root.width)
                verify(about.y >= 0 && about.y + about.height <= root.height)
                verify(about.contentItem.childrenRect.height <= about.contentItem.height + 1)
            }
        }

        function test_keyboardAlone() {
            verify(button("Close").activeFocus && !button("Close").visualFocus)
            keyClick(Qt.Key_Tab)
            verify(button("Licenses").activeFocus)
            keyClick(Qt.Key_Return)
            verify(button("Back").visualFocus)
            // The keyboard doesn't leave the card.
            for (const name of ["Close", "Wakaba", "Alloy"]) {
                keyClick(Qt.Key_Tab)
                verify(button(name).activeFocus, name)
            }
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Tab)
            verify(scroller().activeFocus)
            const end = scroller().contentHeight - scroller().height
            verify(end > 0)
            keyClick(Qt.Key_Down)
            compare(scroller().contentY, 40)
            keyClick(Qt.Key_End)
            compare(scroller().contentY, end)
            keyClick(Qt.Key_PageUp)
            verify(scroller().contentY < end)
            keyClick(Qt.Key_Home)
            compare(scroller().contentY, 0)
            keyClick(Qt.Key_Up)
            compare(scroller().contentY, 0)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !about.visible)
        }
    }
}
