// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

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

    function focusPickerButton() {
        pick.forceActiveFocus(Qt.TabFocusReason)
    }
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
        Fields.replaceText(handleBox, "")
        password.startOver()
        again.startOver()
        warning.checked = false
        warningProblem.visible = false
        tried = false
        sent = false
        passwordProblem = CreateProfilePage.PasswordProblem.None
        if (visible)
            handleBox.forceActiveFocus(Qt.OtherFocusReason)
    }

    // The kid goes on where the focus is now, and reads why.
    function goOn(problem: ProblemText) {
        form.showFocus()
        problem.announce()
    }

    function confirmedPasswordWarning(): bool {
        if (warning.checked)
            return true
        warningProblem.visible = true
        warning.forceActiveFocus(Qt.TabFocusReason)
        goOn(warningProblem)
        return false
    }

    // Creates the profile, or goes to the first field that needs a change.
    function submit() {
        if (working || !confirmedPasswordWarning())
            return
        tried = true
        if (handleProblem !== CreateProfilePage.HandleProblem.None) {
            handleBox.forceActiveFocus(Qt.OtherFocusReason)
            goOn(handleText)
        } else if (password.isEmpty()) {
            passwordProblem = CreateProfilePage.PasswordProblem.Empty
            password.focusInput()
            goOn(passwordText)
        } else if (!again.hasSameText(password)) {
            passwordProblem = CreateProfilePage.PasswordProblem.Different
            again.focusInput()
            goOn(againText)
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
        goOn(failure)
    }

    component Entry: GridLayout {
        property alias label: caption.text

        Layout.fillWidth: true
        Layout.topMargin: 18
        columns: width >= 600 ? 2 : 1
        columnSpacing: 16
        rowSpacing: 8

        FieldLabel {
            id: caption
            Layout.topMargin: 0
            Layout.bottomMargin: 0
            Layout.preferredWidth: 158
        }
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
            Entry {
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
            Entry {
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
            T.CheckBox {
                id: warning

                text: qsTr("I know: only my password opens this profile. If I forget it, nobody can open it for me.")
                enabled: !page.working
                focusPolicy: Qt.StrongFocus
                activeFocusOnTab: true
                Layout.fillWidth: true
                Layout.topMargin: 16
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
            Entry {
                label: qsTr("Password")
                PasswordField {
                    id: password

                    description: qsTr("Password") + (passwordText.text ? ". " + passwordText.text : "")
                    readOnly: page.working
                    Layout.fillWidth: true
                    onEntered: page.submit()
                    onEdited: page.passwordProblem = CreateProfilePage.PasswordProblem.None
                    onSubmitted: (typed) => page.createRequested(handleBox.text, typed)
                }
            }
            ProblemText {
                id: passwordText

                text: page.passwordProblem === CreateProfilePage.PasswordProblem.Empty
                      ? qsTr("Type a password.") : ""
                Layout.topMargin: 8
            }
            Entry {
                label: qsTr("Type it again")
                PasswordField {
                    id: again

                    description: qsTr("Type the password again")
                                 + (againText.text ? ". " + againText.text : "")
                    readOnly: page.working
                    Layout.fillWidth: true
                    onEntered: page.submit()
                    onEdited: page.passwordProblem = CreateProfilePage.PasswordProblem.None
                }
            }
            ProblemText {
                id: againText

                text: page.passwordProblem === CreateProfilePage.PasswordProblem.Different
                      ? qsTr("The passwords are not the same.") : ""
                Layout.topMargin: 8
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
