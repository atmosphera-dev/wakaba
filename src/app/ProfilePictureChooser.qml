// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQuick.Dialogs
import Wakaba.Window

// The chooser belongs to this profiles window, not to a profile-row delegate.
Item {
    id: chooser

    required property ProfilesController controller
    property bool choosing: false
    property bool replacing: false
    signal replacementChosen(url file)

    function open() {
        replacing = false
        choosing = true
    }
    function replace() {
        replacing = true
        choosing = true
    }

    DesktopDialog {
        id: asking

        wanted: chooser.choosing
        onAccepted: {
            const file = (asking.item as FileDialog).selectedFile
            if (chooser.replacing)
                chooser.replacementChosen(file)
            else
                chooser.controller.choosePicture(file)
            chooser.choosing = false
        }
        onRejected: chooser.choosing = false
        sourceComponent: FileDialog {
            objectName: "profilePictureDialog"
            title: qsTr("Choose a profile picture")
            fileMode: FileDialog.OpenFile
            currentFolder: StandardPaths.writableLocation(StandardPaths.PicturesLocation)
            nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.webp *.svg *.gif)"),
                          qsTr("All files (*)")]
        }
    }
}
