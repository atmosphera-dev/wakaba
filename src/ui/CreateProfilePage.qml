// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// Asks for what a new profile needs: a handle, a picture and a password. Which
// handles and pictures are possible is decided outside.
Spread {
    id: page
    minimumLeftWidth: leftPane.minimumWidth
    minimumRightWidth: rightPane.minimumWidth

    enum HandleProblem {
        None,
        Empty,
        TooLong,
        // It has something in it that can't be in a handle.
        Unusable,
        Taken
    }
    // In the order of wakaba::PictureProblem.
    enum PictureProblem {
        None,
        TooLarge,
        Unreadable
    }
    enum PasswordProblem {
        None,
        Empty,
        Different
    }
    enum Attempt {
        Idle,
        Working,
        Failed
    }

    // What the kid typed as the handle.
    property alias handle: handleBox.text
    // What is wrong with that handle.
    property int handleProblem: CreateProfilePage.HandleProblem.None
    // The picture of the profile, also while the kid has not chosen one.
    property url picture
    // What is wrong with the file that was chosen last. The picture stays then.
    property int pictureProblem: CreateProfilePage.PictureProblem.None
    // How creating the profile goes.
    property int attempt: CreateProfilePage.Attempt.Idle

    signal pictureRequested()
    // The password goes to the first one who takes it; see PasswordHandover.
    signal createRequested(string handle, PasswordHandover password)
    signal canceled()

    readonly property bool working: attempt === CreateProfilePage.Attempt.Working
    // Only for what was sent since the page was opened.
    readonly property bool failed: sent && attempt === CreateProfilePage.Attempt.Failed
    property int passwordProblem: CreateProfilePage.PasswordProblem.None
    // Whether the kid tried to create the profile. An empty field is no problem
    // before that.
    property bool tried: false
    property bool sent: false

    // Nothing of the last profile is left.
    function startOver() {
        handleBox.clear()
        password.startOver()
        again.startOver()
        tried = false
        sent = false
        passwordProblem = CreateProfilePage.PasswordProblem.None
        if (visible)
            handleBox.forceActiveFocus(Qt.OtherFocusReason)
    }

    // Creates the profile, or goes to the first field that needs a change.
    function submit() {
        if (working)
            return
        tried = true
        if (handleProblem !== CreateProfilePage.HandleProblem.None) {
            handleBox.forceActiveFocus(Qt.OtherFocusReason)
            handleText.announce()
        } else if (password.isEmpty()) {
            passwordProblem = CreateProfilePage.PasswordProblem.Empty
            password.focusInput()
            passwordText.announce()
        } else if (!again.hasSameText(password)) {
            passwordProblem = CreateProfilePage.PasswordProblem.Different
            again.focusInput()
            againText.announce()
        } else {
            passwordProblem = CreateProfilePage.PasswordProblem.None
            again.startOver()
            sent = true
            password.submit()
        }
    }

    onVisibleChanged: startOver()
    Component.onCompleted: startOver()
    onFailedChanged: if (failed && visible) {
        password.focusInput()
        failure.announce()
    }

    leftLeaf: LeafPane {
        id: leftPane
        contentMinimumWidth: leftColumn.minimumWidth
        anchors.fill: parent
        pageSide: true
        glyph: "star"
        title: qsTr("Your profile")

        LeafColumn {
            id: leftColumn
            anchors.fill: parent
            widest: Theme.setupColumn
            margin: Theme.setupMargin

            LeafHeading {
                text: qsTr("Create a profile")
            }
            LeafText {
                words: qsTr("Pick a handle and a picture you recognize.")
            }
            FieldLabel {
                text: qsTr("Handle")
            }
            TextBox {
                id: handleBox

                label: qsTr("Handle")
                readOnly: page.working
                Accessible.description: handleText.text
                Layout.fillWidth: true
                onAccepted: page.submit()
            }
            ProblemText {
                id: handleText

                text: {
                    switch (page.handleProblem) {
                    case CreateProfilePage.HandleProblem.Empty:
                        return page.tried ? qsTr("Type a handle.") : ""
                    case CreateProfilePage.HandleProblem.TooLong:
                        return qsTr("This handle is too long.")
                    case CreateProfilePage.HandleProblem.Unusable:
                        return qsTr("This handle can't be used. Try other letters.")
                    case CreateProfilePage.HandleProblem.Taken:
                        return qsTr("Another profile has this handle.")
                    default:
                        return ""
                    }
                }
                Layout.topMargin: 8
            }
            FieldLabel {
                text: qsTr("Picture")
            }
            RowLayout {
                spacing: 18

                RoundedPicture {
                    source: page.picture
                    radius: 18
                    Layout.preferredWidth: 70
                    Layout.preferredHeight: 70
                }
                ColumnLayout {
                    spacing: 5

                    LeafButton {
                        glyph: "picture"
                        text: qsTr("Choose a picture")
                        font: Theme.noticeFont
                        enabled: !page.working
                        implicitHeight: 40
                        onClicked: page.pictureRequested()
                    }
                    LeafText {
                        words: qsTr("Use any image on this computer.")
                        font: Theme.leafNoteFont
                        line: Theme.leafNoteLine
                        Layout.topMargin: 0
                    }
                }
            }
            ProblemText {
                text: page.pictureProblem === CreateProfilePage.PictureProblem.TooLarge
                      ? qsTr("This picture is too large. Choose another one.")
                      : page.pictureProblem === CreateProfilePage.PictureProblem.Unreadable
                        ? qsTr("Wakaba can't open this picture. Choose another one.") : ""
                Layout.topMargin: 8
                onTextChanged: if (visible)
                    announce()
            }
            LeafRule {}
            LeafHeading {
                section: true
                text: qsTr("While locked")
            }
            RowLayout {
                spacing: 14
                Layout.topMargin: 17

                RoundedPicture {
                    source: page.picture
                    radius: Theme.profilePictureRadius
                    Layout.preferredWidth: Theme.profilePicture
                    Layout.preferredHeight: Theme.profilePicture
                }
                ColumnLayout {
                    spacing: 2

                    UiText {
                        // Takes the same room without a handle.
                        text: handleBox.text || " "
                        font: Theme.strongFont
                        elide: Text.ElideRight
                        Layout.preferredHeight: 25
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        spacing: 4

                        Icon {
                            name: "lock"
                            size: 19
                        }
                        UiText {
                            text: qsTr("Locked")
                            font: Theme.profileStateFont
                        }
                    }
                }
            }
            LeafText {
                words: qsTr("Everyone using this computer can still see your handle and picture.")
                Layout.topMargin: 17
            }
        }
    }
    rightLeaf: LeafPane {
        id: rightPane
        contentMinimumWidth: rightColumn.minimumWidth
        anchors.fill: parent
        glyph: "lock"
        title: qsTr("Your password")

        LeafColumn {
            id: rightColumn
            anchors.fill: parent
            widest: Theme.setupColumn
            margin: Theme.setupMargin

            LeafHeading {
                text: qsTr("Choose a password")
            }
            LeafText {
                words: qsTr("This password unlocks just this profile.")
            }
            FieldLabel {
                text: qsTr("Password")
            }
            PasswordField {
                id: password

                description: qsTr("Password") + (passwordText.text ? ". " + passwordText.text : "")
                readOnly: page.working
                Layout.fillWidth: true
                onEntered: page.submit()
                onEdited: page.passwordProblem = CreateProfilePage.PasswordProblem.None
                onSubmitted: (typed) => page.createRequested(handleBox.text, typed)
            }
            ProblemText {
                id: passwordText

                text: page.passwordProblem === CreateProfilePage.PasswordProblem.Empty
                      ? qsTr("Type a password.") : ""
                Layout.topMargin: 8
            }
            FieldLabel {
                text: qsTr("Type it again")
            }
            PasswordField {
                id: again

                description: qsTr("Type the password again")
                             + (againText.text ? ". " + againText.text : "")
                readOnly: page.working
                Layout.fillWidth: true
                onEntered: page.submit()
                onEdited: page.passwordProblem = CreateProfilePage.PasswordProblem.None
            }
            ProblemText {
                id: againText

                text: page.passwordProblem === CreateProfilePage.PasswordProblem.Different
                      ? qsTr("The passwords are not the same.") : ""
                Layout.topMargin: 8
            }
            Rectangle {
                color: Theme.notice
                radius: Theme.controlRadius
                Layout.fillWidth: true
                Layout.topMargin: 28
                Layout.preferredHeight: warning.implicitHeight + 32

                RowLayout {
                    id: warning

                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
                    spacing: 14

                    Icon {
                        name: "alert"
                        size: 22
                        color: Theme.sourceInk
                        Layout.alignment: Qt.AlignTop
                    }
                    LeafText {
                        words: qsTr("%1 Nobody can get it back.")
                        values: [qsTr("If you forget your password, everything in this profile is gone.")]
                        Layout.topMargin: 0
                    }
                }
            }
            LeafText {
                words: qsTr("Unlock this profile to remember the sites you visit.")
                Layout.topMargin: 20
            }
            RowLayout {
                spacing: 14
                Layout.topMargin: 24

                LeafButton {
                    look: LeafButton.Look.Main
                    glyph: page.working ? "loading" : "add"
                    text: page.working ? qsTr("Creating...") : qsTr("Create profile")
                    onClicked: page.submit()
                }
                LeafButton {
                    text: qsTr("Cancel")
                    enabled: !page.working
                    onClicked: page.canceled()
                }
            }
            ProblemText {
                id: failure

                text: page.failed ? qsTr("The profile was not created. Type the password again to try once more.")
                                  : ""
                Layout.topMargin: 12
            }
        }
    }
}
