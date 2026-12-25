// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The window while there is no profile yet, and while a new one is made.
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

    signal pictureRequested()
    signal createRequested(string handle, PasswordHandover password)
    // The kid doesn't want a new profile after all.
    signal canceled()
    signal guestWindowRequested()
    signal noProfileWindowRequested()

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        SetupBar {
            empty: !view.hasProfiles
            Layout.fillWidth: true
        }
        FirstStartPage {
            visible: !view.creating
            Layout.fillWidth: true
            Layout.fillHeight: true
            onCreateRequested: view.creating = true
            onGuestWindowRequested: view.guestWindowRequested()
            onNoProfileWindowRequested: view.noProfileWindowRequested()
        }
        CreateProfilePage {
            id: createPage

            visible: view.creating
            Layout.fillWidth: true
            Layout.fillHeight: true
            onPictureRequested: view.pictureRequested()
            onCreateRequested: (handle, password) => view.createRequested(handle, password)
            onCanceled: {
                view.creating = false
                view.canceled()
            }
        }
    }
}
