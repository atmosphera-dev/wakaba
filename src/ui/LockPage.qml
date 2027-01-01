// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// Asks for the password of a locked profile. The password goes to the one who takes
// it from unlockRequested and nowhere else, and is forgotten here right after.
//
// While locking is not finished it says so instead.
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
    property string profileId
    property string downloadName
    property bool managementBusy
    property string managementProblem
    property bool halfDeleted: false
    property bool expanded: false
    property bool confirming: false
    readonly property bool managing: confirming || halfDeleted
    signal deleteRequested(string profileId, string handle)
    signal managementCanceled()
    // Why it is locked, for example "Locked after 15 minutes without use".
    property string reason
    property int attempt: LockPage.Attempt.Idle
    property int passwordResult: SettingsPage.PasswordResult.None
    // How locking goes; see ProfileButton.
    property int lockProgress: ProfileButton.LockProgress.Done
    property bool changesLost: false
    property color actionFill: Theme.deepColor(Theme.WindowKind.Profiles)

    signal unlockRequested(PasswordHandover password)
    // Locking should be tried again.
    signal lockRequested()

    readonly property bool done: lockProgress === ProfileButton.LockProgress.Done
    readonly property bool lockFailed: lockProgress === ProfileButton.LockProgress.Failed

    readonly property bool checking: attempt === LockPage.Attempt.Checking
    readonly property bool refused: attempt === LockPage.Attempt.Refused

    function passwordAdvice(): string {
        switch (passwordResult) {
        case SettingsPage.PasswordResult.Done:
            return qsTr("Your password was changed. Use the new one.")
        case SettingsPage.PasswordResult.WrongPassword:
        case SettingsPage.PasswordResult.Failed:
            return qsTr("Your password was not changed. Use the old one.")
        case SettingsPage.PasswordResult.Unknown:
            return qsTr("Wakaba can't tell which password counts. Try the new one first, then the old one.")
        default:
            return ""
        }
    }

    // Nothing of another profile, or of the last visit here, is left.
    function startOver() {
        confirming = false
        expanded = false
        password.startOver()
        if (halfDeleted)
            return
        if (visible && done)
            password.focusInput()
        else if (visible && lockFailed)
            lockAgain.forceActiveFocus(Qt.OtherFocusReason)
    }

    color: Theme.emptyPage

    onVisibleChanged: startOver()
    onHandleChanged: startOver()
    onProfileIdChanged: startOver()
    onHalfDeletedChanged: startOver()
    onLockProgressChanged: {
        startOver()
        if (lockFailed && visible && !managing)
            lockFailure.announce()
    }
    Component.onCompleted: startOver()
    onRefusedChanged: if (refused && visible && !managing) {
        password.focusInput()
        form.showFocus()
        refusal.announce()
    }

    LeafPane {
        anchors.fill: parent
        visible: page.managing
        title: page.handle
        glyph: "lock"
        ProfileAction {
            anchors.fill: parent
            locked: true
            retryOnly: page.halfDeleted
            handle: page.handle
            picture: page.picture
            profileId: page.profileId
            downloadName: page.downloadName
            busy: page.managementBusy
            problem: page.managementProblem
            onDeleteRequested: (id, handle) => page.deleteRequested(id, handle)
            onCanceled: byKeyboard => {
                page.confirming = false
                remove.forceActiveFocus(byKeyboard ? Qt.TabFocusReason : Qt.OtherFocusReason)
                page.managementCanceled()
            }
        }
    }
    LeafColumn {
        id: form

        visible: !page.managing
        anchors.fill: parent
        widest: Theme.form
        sideMargin: Theme.panePadding
        margin: Theme.panePadding
        centered: true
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
            text: page.done ? page.reason : qsTr("Locking is not finished.")
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        ProblemText {
            objectName: "profileChangesLost"
            text: page.changesLost ? qsTr("The last changes could not be saved") : ""
            horizontalAlignment: Text.AlignHCenter
        }
        ProblemText {
            id: lockFailure

            text: page.lockFailed ? qsTr("Wakaba could not lock this profile. Some of it may still be open.")
                                  : ""
            horizontalAlignment: Text.AlignHCenter
            Layout.topMargin: 7
        }
        FlatButton {
            id: lockAgain

            visible: !page.done
            glyph: page.lockFailed ? "lock" : "loading"
            text: page.lockFailed ? qsTr("Lock it again") : qsTr("Locking...")
            font: Theme.profileFont
            lineHeight: 21
            ink: Theme.onDeep
            fill: page.actionFill
            Layout.topMargin: 7
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.formControl
            onClicked: if (page.lockFailed)
                page.lockRequested()
        }
        UiText {
            id: advice

            text: page.done && form.visible ? page.passwordAdvice() : ""
            visible: text !== ""
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            onTextChanged: if (text) Accessible.announce(text, Accessible.Polite)
        }
        UiText {
            visible: page.done
            text: qsTr("Password")
            font: Theme.fieldLabelFont
            Layout.topMargin: 16
            Accessible.ignored: true
        }
        PasswordField {
            id: password

            visible: page.done
            // It can't get the focus before.
            onVisibleChanged: if (visible && !page.expanded)
                focusInput()
            readOnly: page.checking
            selectionColor: page.actionFill
            description: qsTr("Password for %1").arg(page.handle)
                         + (advice.text ? ". " + advice.text : "")
                         + (page.refused ? (advice.text ? " " : ". ") + refusal.text : "")
            Layout.fillWidth: true
            onEntered: submit()
            onSubmitted: (typed) => page.unlockRequested(typed)
        }
        ProblemText {
            id: refusal

            visible: page.refused && page.done
            text: qsTr("Wrong password. You can try as often as you like.")
            Layout.topMargin: 7
        }
        FlatButton {
            visible: page.done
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
                password.focusInput()
                password.submit()
            }
        }
        UiText {
            visible: page.done
            text: qsTr("Wakaba will remember the sites you visit here.")
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Layout.topMargin: 7
            Layout.fillWidth: true
        }
        LeafRule {
            visible: page.done
            Layout.topMargin: 12
            Layout.bottomMargin: 0
        }
        FlatButton {
            visible: page.done
            enabled: !page.checking
            text: qsTr("Forgot your password?")
            font: Theme.noticeFont
            ink: Theme.blue
            glyph: page.expanded ? "up" : "down"
            Layout.alignment: Qt.AlignHCenter
            Accessible.description: page.expanded ? qsTr("Expanded") : qsTr("Collapsed")
            onClicked: page.expanded = !page.expanded
        }
        UiText {
            visible: page.expanded
            text: qsTr("Nobody can open this profile without the password. You can still delete it.")
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            onVisibleChanged: if (visible) Accessible.announce(text, Accessible.Polite)
        }
        DeleteProfileButton {
            id: remove
            visible: page.expanded
            enabled: !page.checking
            Layout.alignment: Qt.AlignHCenter
            onClicked: {
                password.startOver()
                page.confirming = true
            }
        }
    }
}
