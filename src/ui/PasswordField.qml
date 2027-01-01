// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// A box to type a password in, with a button that shows what was typed.
Rectangle {
    id: field

    // What it is for. Qt never tells the name of a password field, so assistive
    // programs get this as its description.
    property string description
    property bool readOnly: false
    property color selectionColor: Theme.deepColor(Theme.WindowKind.Profiles)

    // The password, on its way to whoever takes it; see PasswordHandover.
    signal submitted(PasswordHandover password)
    signal pairSubmitted(PasswordHandover current, PasswordHandover next)
    // Return was pressed.
    signal entered()
    signal edited()

    readonly property PasswordInput input: input

    // Sends the password and forgets it.
    function submit() {
        input.submit()
    }
    function submitWith(next: PasswordField) {
        input.submitWith(next.input)
    }
    function startOver() {
        input.wipe()
        input.shown = false
    }
    function isEmpty(): bool {
        return input.isEmpty()
    }
    function hasSameText(other: PasswordField): bool {
        return input.hasSameText(other.input)
    }
    function focusInput() {
        input.forceActiveFocus(Qt.OtherFocusReason)
    }

    implicitWidth: 200
    implicitHeight: Theme.formControl
    radius: Theme.tabRadius
    color: Theme.passwordField
    border.width: 1
    border.color: Theme.addressFieldBorder

    FocusRing {
        around: Theme.tabRadius
        visible: input.activeFocus
    }
    RowLayout {
        anchors { fill: parent; leftMargin: 15; rightMargin: 15 }
        spacing: Theme.controlGap

        PasswordInput {
            id: input

            font: Theme.bodyFont
            color: Theme.ink
            selectionColor: field.selectionColor
            selectedTextColor: Theme.onDeep
            readOnly: field.readOnly
            clip: true
            Layout.fillWidth: true
            Accessible.role: Accessible.EditableText
            Accessible.passwordEdit: true
            Accessible.focusable: true
            Accessible.description: field.description
            Keys.onReturnPressed: field.entered()
            Keys.onEnterPressed: field.entered()
            onSubmitted: (password) => field.submitted(password)
            onPairSubmitted: (current, next) => field.pairSubmitted(current, next)
            onEdited: field.edited()
        }
        FlatButton {
            glyph: "eye"
            label: qsTr("Show password")
            checkable: true
            checked: input.shown
            onToggled: input.shown = checked
        }
    }
}
