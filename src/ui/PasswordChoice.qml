// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// The same promise, password and repetition for a new profile or a new password.
ColumnLayout {
    id: choice

    required property bool working
    property bool replacing: false
    property int problem: CreateProfilePage.PasswordProblem.None
    signal entered()
    signal submitted(PasswordHandover password)
    signal attention(ProblemText message)

    spacing: 0
    Layout.fillWidth: true

    function clearFields() {
        password.startOver()
        again.startOver()
        problem = CreateProfilePage.PasswordProblem.None
    }

    function startOver() {
        clearFields()
        warning.checked = false
        warningProblem.visible = false
    }

    function focusPassword() {
        password.focusInput()
    }

    function confirmedPasswordWarning(): bool {
        if (warning.checked)
            return true
        warningProblem.visible = true
        warning.forceActiveFocus(Qt.TabFocusReason)
        attention(warningProblem)
        return false
    }

    function valid(): bool {
        if (password.isEmpty()) {
            problem = CreateProfilePage.PasswordProblem.Empty
            focusPassword()
            attention(passwordText)
        } else if (!again.hasSameText(password)) {
            problem = CreateProfilePage.PasswordProblem.Different
            again.focusInput()
            attention(againText)
        } else {
            problem = CreateProfilePage.PasswordProblem.None
            return true
        }
        return false
    }

    function submit(current: PasswordField) {
        again.startOver()
        if (current)
            current.submitWith(password)
        else
            password.submit()
    }

    T.CheckBox {
        id: warning

        text: qsTr("I know: only my password opens this profile. If I forget it, nobody can open it for me.")
        enabled: !choice.working
        focusPolicy: Qt.StrongFocus
        activeFocusOnTab: true
        Layout.fillWidth: true
        Layout.topMargin: choice.replacing ? 24 : 16
        implicitHeight: implicitContentHeight + topPadding + bottomPadding
        padding: 12
        readonly property rect revealRectangle: Qt.rect(0, 0, width,
            warningProblem.visible ? warningProblem.y + warningProblem.height - y : height)
        Accessible.role: Accessible.CheckBox
        Accessible.name: text
        Accessible.checkable: true
        Accessible.checked: checked
        Accessible.description: warningProblem.visible ? warningProblem.text : ""
        Accessible.onToggleAction: click()
        onCheckedChanged: if (checked) warningProblem.visible = false

        background: Rectangle {
            color: Theme.current
            radius: Theme.controlRadius
            FocusRing { visible: warning.visualFocus }
        }
        contentItem: RowLayout {
            spacing: 12
            Rectangle {
                implicitWidth: 24
                implicitHeight: 24
                radius: 5
                color: warning.checked ? Theme.blue : Theme.card
                border.color: Theme.blue
                border.width: 2
                Layout.alignment: Qt.AlignTop
                Icon {
                    anchors.centerIn: parent
                    visible: warning.checked
                    name: "check"
                    size: 18
                    color: Theme.onDeep
                }
            }
            LeafText {
                words: warning.text
                Layout.topMargin: 0
                Accessible.ignored: true
            }
        }
    }
    ProblemText {
        id: warningProblem
        visible: false
        text: qsTr("Please read this first")
        Layout.topMargin: 8
    }
    ProfileEntry {
        id: first
        stacked: choice.replacing
        label: choice.replacing ? qsTr("New password") : qsTr("Password")
        PasswordField {
            id: password

            description: first.label + (passwordText.text ? ". " + passwordText.text : "")
            readOnly: choice.working
            Layout.fillWidth: true
            onEntered: choice.entered()
            onEdited: choice.problem = CreateProfilePage.PasswordProblem.None
            onSubmitted: typed => choice.submitted(typed)
        }
    }
    ProblemText {
        id: passwordText
        text: choice.problem === CreateProfilePage.PasswordProblem.Empty ? qsTr("Type a password.") : ""
        Layout.topMargin: 8
    }
    ProfileEntry {
        stacked: choice.replacing
        label: qsTr("Type it again")
        PasswordField {
            id: again

            description: qsTr("Type the password again") + (againText.text ? ". " + againText.text : "")
            readOnly: choice.working
            Layout.fillWidth: true
            onEntered: choice.entered()
            onEdited: choice.problem = CreateProfilePage.PasswordProblem.None
        }
    }
    ProblemText {
        id: againText
        text: choice.problem === CreateProfilePage.PasswordProblem.Different
              ? qsTr("The passwords are not the same.") : ""
        Layout.topMargin: 8
    }
}
