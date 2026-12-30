// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// The welcome page, and the form for a new profile.
FocusScope {
    id: view

    // Whether there are other profiles.
    property bool hasProfiles: false
    // Whether the form for a new profile is shown.
    property bool creating: false

    // See CreateProfilePage.
    property alias handle: createPage.handle
    property alias handleProblem: createPage.handleProblem
    property alias picture: createPage.picture
    property alias pictureProblem: createPage.pictureProblem
    property alias attempt: createPage.attempt
    property string iconId
    property bool picking: false
    onCreatingChanged: picking = false
    signal iconChosen(string iconId)

    // The kid wants a profile, and the form for it.
    signal started()
    signal pictureRequested()
    signal createRequested(string handle, PasswordHandover password)
    // The kid doesn't want a new profile after all.
    signal canceled()
    property alias guestIcon: firstStart.guestIcon
    property alias noProfileIcon: firstStart.noProfileIcon
    signal guestChosen()
    signal noProfileChosen()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        enabled: !view.picking

        FirstStartPage {
            id: firstStart

            visible: !view.creating
            Layout.fillWidth: true
            Layout.fillHeight: true
            onCreateRequested: view.started()
            onGuestChosen: view.guestChosen()
            onNoProfileChosen: view.noProfileChosen()
        }
        CreateProfilePage {
            id: createPage

            visible: view.creating
            Layout.fillWidth: true
            Layout.fillHeight: true
            onPictureRequested: view.pictureRequested()
            onPickerRequested: view.picking = true
            onCreateRequested: (handle, password) => view.createRequested(handle, password)
            onCanceled: view.canceled()
        }
    }
    Loader {
        anchors.fill: parent
        active: view.picking
        focus: active
        sourceComponent: IconPicker {
            creating: true
            handle: view.handle
            profileIcon: view.iconId
            onPicked: (kind, id) => {
                view.iconChosen(id)
                closeRequested()
            }
            onPictureRequested: {
                closeRequested()
                view.pictureRequested()
            }
            onCloseRequested: {
                view.picking = false
                createPage.focusPickerButton()
            }
        }
    }
}
