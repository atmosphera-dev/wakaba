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

    function open() {
        choosing = true
    }

    Loader {
        active: chooser.choosing
        onLoaded: (item as FileDialog).open()
        sourceComponent: FileDialog {
            objectName: "profilePictureDialog"
            property bool retiring: false

            function retire() {
                retiring = true
                close()
            }

            Component.onDestruction: retire()
            title: qsTr("Choose a profile picture")
            fileMode: FileDialog.OpenFile
            currentFolder: StandardPaths.writableLocation(StandardPaths.PicturesLocation)
            nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.webp *.svg *.gif)"),
                          qsTr("All files (*)")]
            onAccepted: {
                if (!retiring) {
                    chooser.controller.choosePicture(selectedFile)
                    chooser.choosing = false
                }
            }
            onRejected: {
                if (!retiring)
                    chooser.choosing = false
            }
        }
    }
}
