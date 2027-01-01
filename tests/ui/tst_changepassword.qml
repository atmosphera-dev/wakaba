// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import QtTest
import Wakaba.Ui
import Wakaba.Fakes
import "Finder.js" as Finder

Item {
    id: root
    width: 650
    height: 750

    Component {
        id: fixture
        FakeSettings {
            anchors.fill: parent
            property int requests: 0
            onChangePasswordRequested: (id, current, next) => {
                if (id === "school-id" && current && next && current !== next)
                    ++requests
                passwordResult = SettingsPage.PasswordResult.None
                changingPassword = true
            }
        }
    }

    Component {
        id: popup
        Window { width: 650; height: 750; visible: true }
    }

    TestCase {
        name: "ChangePassword"
        when: windowShown
        property var page
        property var fields
        property var warning

        function init() {
            page = createTemporaryObject(fixture, root)
            verify(page)
            compare(button("Change password"), undefined)
            page.canChangePassword = true
            waitForPolish(root.Window.window)
        }

        function button(name) {
            return Finder.all(page, it => it instanceof T.AbstractButton && it.Accessible.name === name)[0]
        }

        function has(text) {
            return Finder.all(page, it => it instanceof UiText && it.Accessible.name === text).length > 0
        }

        function open() {
            button("Change password").forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            waitForPolish(root.Window.window)
            fields = Finder.all(page, it => it instanceof PasswordInput)
            compare(fields.length, 3)
            verify(fields[0].activeFocus)
            warning = Finder.all(page, it => it instanceof T.CheckBox)[0]
            verify(!warning.checked)
            verify(!has("Please read this first"))
        }

        function fill() {
            for (const field of fields) {
                field.forceActiveFocus()
                keyClick(field === fields[0] ? "a" : "b")
                verify(!field.isEmpty())
            }
        }

        function wiped() {
            for (const field of fields)
                verify(field.isEmpty() && !field.shown)
        }

        function test_checks() {
            open()
            keyClick(Qt.Key_Return)
            verify(warning.activeFocus)
            verify(has("Please read this first"))
            keyClick(Qt.Key_Space)
            verify(!has("Please read this first"))
            fields[0].forceActiveFocus()
            keyClick(Qt.Key_Return)
            verify(has("Type your current password."))
            keyClick("a")
            keyClick(Qt.Key_Return)
            verify(has("Type a password."))
            keyClick("b")
            keyClick(Qt.Key_Return)
            verify(has("The passwords are not the same."))
            verify(fields[2].activeFocus)
            compare(page.requests, 0)
        }

        function test_leave() {
            for (const exit of ["Cancel", "Back to profile settings", "Escape", "hide", "lock", "switch"]) {
                open()
                fill()
                fields[0].shown = true
                if (exit === "Escape")
                    keyClick(Qt.Key_Escape)
                else if (exit === "hide")
                    page.visible = false
                else if (exit === "lock")
                    page.canChangePassword = false
                else if (exit === "switch")
                    page.profileId = "other"
                else
                    mouseClick(button(exit))
                verify(!page.managing, exit)
                wiped()
                page.visible = true
                page.canChangePassword = true
                waitForPolish(root.Window.window)
                if (exit === "Escape" || exit === "Cancel")
                    compare(button("Change password").visualFocus, exit === "Escape")
            }
        }

        function test_closeWindow() {
            open()
            fill()
            const window = createTemporaryObject(popup, root)
            page.parent = window.contentItem
            window.requestActivate()
            tryCompare(window, "active", true)
            for (const field of fields)
                verify(!field.isEmpty())
            window.close()
            tryCompare(window, "visible", false)
            wiped()
            page.parent = root
        }

        function test_changeInAnotherWindow() {
            open()
            fill()
            page.changingPassword = true
            wiped()
            verify(!button("Changing...").enabled)
            keyClick(Qt.Key_Return)
            compare(page.requests, 0)
        }

        function test_results() {
            page.changingPassword = true
            for (const name of ["Change password", "Change handle", "Delete profile"])
                verify(!button(name).enabled)
            page.changingPassword = false
            open()
            mouseClick(warning)
            const results = SettingsPage.PasswordResult
            for (const result of [results.WrongPassword, results.WrongPassword, results.Failed,
                                  results.Unknown, results.Done]) {
                const before = page.requests
                fill()
                keyClick(Qt.Key_Return)
                keyClick(Qt.Key_Return)
                keyClick(Qt.Key_Escape)
                compare(page.requests, before + 1)
                verify(page.managing)
                wiped()
                page.changingPassword = false
                page.passwordResult = result
                wiped()
                if (result === results.WrongPassword) {
                    verify(fields[0].activeFocus)
                    verify(fields[0].Accessible.description.includes("The current password is wrong. Nothing changed."))
                } else if (result === results.Failed) {
                    verify(has("The password was not changed. The old one still works."))
                } else if (result === results.Unknown) {
                    verify(has("Wakaba can't tell whether the new password counts yet. Keep both until you have unlocked once."))
                    verify(!has("The password was not changed. The old one still works."))
                }
            }
            verify(!page.managing)
            verify(has("Your new password works from now on."))
            page.groups = page.example
            page.scope = SettingsPage.Scope.Global
            page.scope = SettingsPage.Scope.Profile
            verify(!has("Your new password works from now on."))
            open()
            keyClick(Qt.Key_Escape)
            verify(!has("Your new password works from now on."))
        }
    }
}
