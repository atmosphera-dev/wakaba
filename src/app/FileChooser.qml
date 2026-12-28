// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQuick.Dialogs
import Wakaba.Engine

// Asks the kid for the files a page wants, with the file dialog of the desktop. That one
// is only loaded once it is needed.
Item {
    id: chooser

    required property FileRequest request
    // The dialog waits until this is true.
    property bool shown: true

    Loader {
        active: chooser.shown && chooser.request.kind !== FileRequest.None
        onLoaded: (item as FileDialog).open()
        sourceComponent: FileDialog {
            objectName: "fileDialog"
            property bool retiring: false

            function retire() {
                retiring = true
                close()
            }

            Component.onDestruction: retire()
            title: chooser.request.kind === FileRequest.Files
                   ? qsTr("Choose files for this site") : qsTr("Choose a file for this site")
            fileMode: chooser.request.kind === FileRequest.Files ? FileDialog.OpenFiles
                                                                 : FileDialog.OpenFile
            currentFolder: StandardPaths.writableLocation(StandardPaths.HomeLocation)
            nameFilters: {
                const all = qsTr("All files (*)")
                const patterns = chooser.request.patterns
                return patterns.length === 0 ? [all]
                     : [qsTr("Files that fit (%1)").arg(patterns.join(" ")), all]
            }
            onAccepted: {
                if (!retiring)
                    chooser.request.choose(selectedFiles)
            }
            onRejected: {
                if (!retiring)
                    chooser.request.cancel()
            }
        }
    }
}
