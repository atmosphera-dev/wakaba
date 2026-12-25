// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// Asks for the password of a locked profile. The password is given to
// unlockRequested and nowhere else, and forgotten here right after.
Rectangle {
    id: page

    // How the last try to unlock went.
    enum Attempt {
        Idle,
        Checking,
        Refused
    }

    property string handle
    property url picture
    // Why it is locked, for example "Locked after 15 minutes without use".
    property string reason
    property int attempt: LockPage.Attempt.Idle
    property color actionFill: Theme.deepColor(Theme.WindowKind.Profiles)

    signal unlockRequested(string password)

    readonly property bool checking: attempt === LockPage.Attempt.Checking
    readonly property bool refused: attempt === LockPage.Attempt.Refused

    // Nothing of another profile, or of the last visit here, is left.
    function startOver() {
        password.wipe()
        password.shown = false
        if (visible)
            password.forceActiveFocus(Qt.OtherFocusReason)
    }

    color: Theme.emptyPage

    onVisibleChanged: startOver()
    onHandleChanged: startOver()
    Component.onCompleted: startOver()
    onRefusedChanged: if (refused && visible) {
        password.forceActiveFocus(Qt.OtherFocusReason)
        page.Accessible.announce(refusal.text, Accessible.Assertive)
    }

    ColumnLayout {
        id: form

        anchors.verticalCenter: parent.verticalCenter
        // In the middle, on a whole pixel.
        x: Math.round((parent.width - width) / 2)
        width: Math.min(Theme.form, parent.width - 2 * Theme.panePadding)
        spacing: 12

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: picture.height

            // The form rounds its own place up, so this one goes down. Otherwise the
            // picture is a pixel off the middle of the page.
            RoundedPicture {
                id: picture

                x: Math.floor((parent.width - width) / 2)
                width: 70
                height: 70
                source: page.picture
                radius: 18
            }
        }
        UiText {
            text: page.handle
            font: Theme.emptyTitleFont
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            Layout.preferredHeight: Theme.emptyTitleLine
            Layout.fillWidth: true
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        UiText {
            text: page.reason
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        UiText {
            text: qsTr("Password")
            font: Theme.fieldLabelFont
            Layout.topMargin: 16
            Accessible.ignored: true
        }
        Rectangle {
            radius: Theme.tabRadius
            color: Theme.passwordField
            border.width: 1
            border.color: Theme.addressFieldBorder
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.formControl

            FocusRing {
                around: Theme.tabRadius
                visible: password.activeFocus
            }
            RowLayout {
                anchors { fill: parent; leftMargin: 15; rightMargin: 15 }
                spacing: Theme.controlGap

                PasswordInput {
                    id: password

                    font: Theme.bodyFont
                    color: Theme.ink
                    selectionColor: page.actionFill
                    selectedTextColor: Theme.onDeep
                    readOnly: page.checking
                    clip: true
                    Layout.fillWidth: true
                    Accessible.role: Accessible.EditableText
                    Accessible.passwordEdit: true
                    Accessible.focusable: true
                    // Qt never tells the name of a password field, so what it is for
                    // has to be the description.
                    Accessible.description: page.refused
                                            ? qsTr("Password for %1. %2").arg(page.handle)
                                                                         .arg(refusal.text)
                                            : qsTr("Password for %1").arg(page.handle)
                    onSubmitted: (typed) => page.unlockRequested(typed)
                }
                FlatButton {
                    glyph: "eye"
                    label: qsTr("Show password")
                    checkable: true
                    checked: password.shown
                    onToggled: password.shown = checked
                }
            }
        }
        UiText {
            id: refusal

            visible: page.refused
            text: qsTr("Wrong password. You can try as often as you like.")
            font: Theme.profileFont
            color: Theme.changed
            wrapMode: Text.Wrap
            Layout.topMargin: 7
            Layout.fillWidth: true
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        FlatButton {
            glyph: page.checking ? "loading" : "unlock"
            text: page.checking ? qsTr("Checking...") : qsTr("Unlock %1").arg(page.handle)
            font: Theme.profileFont
            lineHeight: 21
            ink: Theme.onDeep
            fill: page.actionFill
            Layout.topMargin: page.refused ? 0 : 7
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.formControl
            onClicked: {
                password.forceActiveFocus(Qt.OtherFocusReason)
                password.submit()
            }
        }
        UiText {
            text: qsTr("Wakaba will remember the sites you visit here.")
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Layout.topMargin: 7
            Layout.fillWidth: true
        }
    }
}
