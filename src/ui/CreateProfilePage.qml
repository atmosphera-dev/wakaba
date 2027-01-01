// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Fields.js" as Fields

// Asks for what a new profile needs: a handle, a picture and a password. Which
// handles and pictures are possible is decided outside.
LeafPane {
    id: page
    glyph: "lock"
    title: qsTr("Password profiles")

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
    signal pickerRequested()
    signal colorPickerRequested()

    function focusColorButton() {
        colorButton.forceActiveFocus(Qt.TabFocusReason)
    }

    function focusPickerButton() {
        pick.forceActiveFocus(Qt.TabFocusReason)
    }
    // The password goes to the first one who takes it; see PasswordHandover.
    signal createRequested(string handle, PasswordHandover password)
    signal canceled()

    readonly property bool working: attempt === CreateProfilePage.Attempt.Working
    // Only for what was sent since the page was opened.
    readonly property bool failed: sent && attempt === CreateProfilePage.Attempt.Failed
    property alias passwordProblem: choice.problem
    // Whether the kid tried to create the profile. An empty field is no problem
    // before that.
    property bool tried: false
    property bool sent: false

    // Nothing of the last profile is left.
    function startOver() {
        Fields.replaceText(handleBox, "")
        choice.startOver()
        tried = false
        sent = false
        if (visible)
            handleBox.forceActiveFocus(Qt.OtherFocusReason)
    }

    // The kid goes on where the focus is now, and reads why.
    function goOn(problem: ProblemText) {
        form.showFocus()
        problem.announce()
    }

    function confirmedPasswordWarning(): bool {
        return choice.confirmedPasswordWarning()
    }

    // Creates the profile, or goes to the first field that needs a change.
    function submit() {
        if (working || !confirmedPasswordWarning())
            return
        tried = true
        if (handleProblem !== CreateProfilePage.HandleProblem.None) {
            handleBox.forceActiveFocus(Qt.OtherFocusReason)
            goOn(handleText)
        } else if (choice.valid()) {
            sent = true
            choice.submit(null)
        }
    }

    onVisibleChanged: startOver()
    Component.onCompleted: startOver()
    onFailedChanged: if (failed && visible) {
        choice.focusPassword()
        goOn(failure)
    }

    LeafColumn {
        id: form

        anchors.fill: parent
        widest: Theme.sheetWidth

        ColumnLayout {
            spacing: 0

            LeafHeading {
                text: qsTr("Create a profile")
            }
            LeafText {
                words: qsTr("Pick a handle and a picture you recognize.")
            }
            ProfileEntry {
                label: qsTr("Handle")
                TextBox {
                    id: handleBox

                    label: qsTr("Handle")
                    readOnly: page.working
                    Accessible.description: handleText.text
                    Layout.fillWidth: true
                    onAccepted: page.submit()
                }
            }
            HandleProblemText {
                id: handleText

                problem: page.handleProblem
                tried: page.tried
                Layout.topMargin: 8
            }
            ProfileEntry {
                label: qsTr("Picture")
                RowLayout {
                    spacing: 18
                    Layout.fillWidth: true

                    RoundedPicture {
                        source: page.picture
                        radius: 10
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                    }
                    Flow {
                        spacing: 10
                        Layout.fillWidth: true

                        LeafButton {
                            id: pick
                            text: qsTr("Pick an icon")
                            font: Theme.noticeFont
                            enabled: !page.working
                            implicitHeight: 40
                            onClicked: page.pickerRequested()
                        }
                        LeafButton {
                            id: colorButton
                            text: qsTr("Pick a color")
                            font: Theme.noticeFont
                            enabled: !page.working
                            implicitHeight: 40
                            onClicked: page.colorPickerRequested()
                        }
                        LeafButton {
                            glyph: "picture"
                            text: qsTr("Choose a picture")
                            font: Theme.noticeFont
                            enabled: !page.working
                            implicitHeight: 40
                            onClicked: page.pictureRequested()
                        }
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
            LeafNote {
                words: qsTr("Others can see your handle and picture even when this profile is locked.")
                Layout.topMargin: 17
            }
        }
        ColumnLayout {
            spacing: 0
            Layout.topMargin: 24

            LeafHeading {
                section: true
                text: qsTr("Choose a password")
            }
            LeafText {
                words: qsTr("This password unlocks just this profile.")
            }
            PasswordChoice {
                id: choice
                working: page.working
                onAttention: message => page.goOn(message)
                onEntered: page.submit()
                onSubmitted: typed => page.createRequested(handleBox.text, typed)
            }
            ProblemText {
                id: failure

                text: page.failed ? qsTr("The profile was not created. Type the password again to try once more.")
                                  : ""
                Layout.topMargin: 12
            }
        }
        actions: [
            LeafButton {
                look: LeafButton.Look.Main
                glyph: page.working ? "loading" : "add"
                text: page.working ? qsTr("Creating...") : qsTr("Create profile")
                onClicked: page.submit()
            },
            LeafButton {
                text: qsTr("Cancel")
                enabled: !page.working
                onClicked: page.canceled()
            }
        ]
    }
}
