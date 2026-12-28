// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 1294
    height: 845

    LockPage {
        id: page

        width: parent.width
        height: parent.height
        handle: "personal"
        reason: "Locked after 15 minutes without use"
        onUnlockRequested: (password) => requests.passwords.push(backend.take(password))
    }
    Item {
        id: elsewhere

        activeFocusOnTab: true
    }
    FakeBackend {
        id: backend
    }
    SignalSpy {
        id: locks

        target: page
        signalName: "lockRequested"
    }

    TestCase {
        id: requests

        // Every password that was sent.
        property list<string> passwords

        name: "LockPage"
        when: windowShown

        function field() {
            return Finder.all(page, (item) => item instanceof PasswordInput)[0]
        }
        function named(name) {
            return Finder.all(page, (item) => item.Accessible.name === name)[0]
        }
        function type(text) {
            for (const letter of text)
                keyClick(letter)
        }

        function init() {
            page.handle = "personal"
            page.attempt = LockPage.Attempt.Idle
            page.lockProgress = ProfileButton.LockProgress.Done
            page.changesLost = false
            locks.clear()
            page.visible = false
            page.visible = true
            waitForPolish(root.Window.window)
            passwords = []
        }

        function test_unlock_data() {
            return [{ tag: "Enter" }, { tag: "mouse" }, { tag: "Space on the button" }]
        }
        function test_unlock(data) {
            verify(field().activeFocus)
            compare(field().Accessible.description, "Password for personal")
            type("abc")
            if (data.tag === "Enter") {
                keyClick(Qt.Key_Return)
            } else if (data.tag === "mouse") {
                mouseClick(named("Unlock personal"))
            } else {
                keyClick(Qt.Key_Tab)
                verify(named("Show password").activeFocus)
                keyClick(Qt.Key_Tab)
                keyClick(Qt.Key_Space)
            }
            compare(passwords.length, 1)
            compare(passwords[0], "abc")
            // Nothing is left to send again.
            keyClick(Qt.Key_Return)
            mouseClick(named("Unlock personal"))
            compare(passwords.length, 1)
        }

        function test_checking() {
            page.attempt = LockPage.Attempt.Checking
            type("abc")
            keyClick(Qt.Key_Return)
            mouseClick(named("Checking..."))
            compare(passwords.length, 0)
            page.attempt = LockPage.Attempt.Idle
            keyClick(Qt.Key_Return)
            compare(passwords.length, 0)
        }

        function test_refused() {
            const text = "Wrong password. You can try as often as you like."
            verify(!named(text))
            type("abc")
            keyClick(Qt.Key_Return)
            page.attempt = LockPage.Attempt.Checking
            elsewhere.forceActiveFocus()
            page.attempt = LockPage.Attempt.Refused
            verify(named(text))
            compare(field().Accessible.description, "Password for personal. " + text)
            // Ready for the next try.
            verify(field().activeFocus)
            type("abcd")
            keyClick(Qt.Key_Return)
            compare(passwords[1], "abcd")
        }

        // While something may still be open it doesn't say that it is locked.
        function test_lockingIsNotFinished() {
            const texts = () => Finder.all(page, (item) => item instanceof UiText)
                                      .map((item) => item.text)
            type("abc")
            page.lockProgress = ProfileButton.LockProgress.Working
            verify(!field())
            verify(texts().includes("Locking is not finished."))
            verify(!texts().some((text) => /^Locked|^Unlock/.test(text)))
            mouseClick(named("Locking..."))
            compare(locks.count, 0)

            page.lockProgress = ProfileButton.LockProgress.Failed
            verify(texts().includes("Wakaba could not lock this profile. Some of it may still be open."))
            verify(!texts().some((text) => /^Locked|^Unlock/.test(text)))
            const again = named("Lock it again")
            verify(again.activeFocus)
            keyClick(Qt.Key_Return)
            waitForPolish(root.Window.window)
            mouseClick(again)
            compare(locks.count, 2)

            page.lockProgress = ProfileButton.LockProgress.Done
            verify(texts().includes("Locked after 15 minutes without use"))
            verify(field().activeFocus)
            // What was typed before is gone.
            keyClick(Qt.Key_Return)
            compare(passwords.length, 0)
        }

        function test_eye() {
            const eye = named("Show password")
            verify(!field().shown)
            mouseClick(eye)
            verify(field().shown)
            verify(eye.checked)
            mouseClick(eye)
            verify(!field().shown)
            eye.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Space)
            verify(field().shown)
            keyClick(Qt.Key_Return)
            verify(!field().shown)
        }
        function test_changesLost() {
            const text = "The last changes could not be saved"
            verify(!named(text))
            page.changesLost = true
            verify(named(text))
            page.changesLost = false
            verify(!named(text))
        }

        function test_nothingStays_data() {
            return [{ tag: "page goes away" }, { tag: "another profile" }]
        }
        function test_nothingStays(data) {
            mouseClick(named("Show password"))
            field().forceActiveFocus()
            type("abc")
            if (data.tag === "another profile") {
                page.handle = "general"
            } else {
                page.visible = false
                page.visible = true
            }
            verify(!field().shown)
            verify(field().activeFocus)
            keyClick(Qt.Key_Return)
            compare(passwords.length, 0)
        }

        // While it is not shown it leaves the keyboard where it is.
        function test_hidden() {
            page.visible = false
            elsewhere.forceActiveFocus()
            page.handle = "general"
            page.attempt = LockPage.Attempt.Refused
            verify(elsewhere.activeFocus)
        }

        function test_narrowPage() {
            page.attempt = LockPage.Attempt.Refused
            page.width = 300
            waitForPolish(root.Window.window)
            for (const item of Finder.all(page, (item) => item instanceof UiText)) {
                const place = Finder.placeIn(item, page)
                verify(item.contentWidth <= item.width + 1, item.text)
                verify(place.x >= 0 && place.x + place.width <= page.width, item.text)
            }
            page.width = Qt.binding(() => root.width)
        }

        function test_layout_data() {
            return [{ tag: "idle", attempt: LockPage.Attempt.Idle },
                    { tag: "refused", attempt: LockPage.Attempt.Refused }]
        }
        function test_layout(data) {
            page.attempt = data.attempt
            waitForPolish(root.Window.window)
            const button = named("Unlock personal")
            compare(button.width, 395)
            compare(button.height, 48)
            for (const item of [button, named("personal"),
                                Finder.all(page, (item) => item instanceof RoundedPicture)[0]])
                fuzzyCompare(Finder.centerX(item, page), page.width / 2, 0.51)
            const eye = named("Show password")
            fuzzyCompare(Finder.centerY(eye, page), Finder.centerY(field(), page), 0.51)
        }
    }
}
