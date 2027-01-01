// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

LeafColumn {
    id: form

    required property string handle
    required property bool busy
    required property int result
    property bool awaiting: false
    property string currentProblem
    property string failure
    signal requested(PasswordHandover current, PasswordHandover next)
    signal canceled(bool byKeyboard)
    signal done()

    widest: Theme.sheetWidth

    function startOver() {
        awaiting = false
        currentProblem = ""
        failure = ""
        current.startOver()
        choice.startOver()
        if (visible)
            current.focusInput()
    }

    function attention(message: ProblemText) {
        showFocus()
        message.announce()
    }

    function submit() {
        if (!visible || !enabled || busy || awaiting || !choice.confirmedPasswordWarning())
            return
        if (current.isEmpty()) {
            currentProblem = qsTr("Type your current password.")
            current.focusInput()
            attention(currentError)
        } else if (choice.valid()) {
            failure = ""
            choice.submit(current)
        }
    }

    function receive() {
        if (!visible || !awaiting || result === SettingsPage.PasswordResult.None)
            return
        awaiting = false
        if (result === SettingsPage.PasswordResult.Done) {
            done()
            return
        }
        current.focusInput()
        if (result === SettingsPage.PasswordResult.WrongPassword) {
            currentProblem = qsTr("The current password is wrong. Nothing changed.")
            attention(currentError)
        } else {
            failure = result === SettingsPage.PasswordResult.Failed
                      ? qsTr("The password was not changed. The old one still works.")
                      : qsTr("Wakaba can't tell whether the new password counts yet. Keep both until you have unlocked once.")
            attention(message)
        }
    }

    onVisibleChanged: startOver()
    onResultChanged: receive()
    onBusyChanged: if (busy && visible && !awaiting) startOver()
    Connections {
        target: form.Window.window
        function onVisibleChanged() {
            if (!form.Window.window.visible)
                form.startOver()
        }
    }

    LeafButton {
        text: qsTr("Back to profile settings")
        glyph: "back"
        horizontalPadding: Theme.controlPadding
        edge: "transparent"
        fill: "transparent"
        enabled: !form.busy
        Layout.bottomMargin: 12
        onClicked: form.canceled(visualFocus)
        ProfileNavigationPress {}
    }
    LeafHeading { text: qsTr("Change password") }
    LeafText {
        words: qsTr("For %1")
        values: [form.handle]
    }
    ProfileEntry {
        stacked: true
        label: qsTr("Current password")
        PasswordField {
            id: current
            Layout.fillWidth: true
            readOnly: form.busy || form.awaiting
            description: qsTr("Current password") + (form.currentProblem ? ". " + form.currentProblem : "")
            onEdited: form.currentProblem = ""
            onEntered: form.submit()
            onPairSubmitted: (old, next) => {
                form.awaiting = true
                current.startOver()
                choice.clearFields()
                form.requested(old, next)
            }
        }
    }
    ProblemText {
        id: currentError
        text: form.currentProblem
        Layout.topMargin: 8
    }
    ProblemText {
        id: message
        text: form.failure
        Layout.topMargin: 8
    }
    PasswordChoice {
        id: choice
        working: form.busy || form.awaiting
        replacing: true
        onEntered: form.submit()
        onAttention: problemText => form.attention(problemText)
    }
    Flow {
        Layout.fillWidth: true
        Layout.topMargin: 28
        spacing: 12
        LeafButton {
            look: LeafButton.Look.Main
            text: form.busy ? qsTr("Changing...") : qsTr("Change password")
            enabled: !form.busy && !form.awaiting
            onClicked: form.submit()
        }
        LeafButton {
            text: qsTr("Cancel")
            fill: "transparent"
            edge: "transparent"
            enabled: !form.busy
            onClicked: form.canceled(visualFocus)
            ProfileNavigationPress {}
        }
    }
}
