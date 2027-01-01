// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQuick.Dialogs
import Wakaba.Engine

// Asks the kid for the files a page wants, with the file dialog of the desktop.
Item {
    id: chooser

    required property FileRequest request
    // The dialog waits until this is true.
    property bool shown: true

    DesktopDialog {
        id: asking

        wanted: chooser.shown && chooser.request.kind !== FileRequest.None
        onAccepted: chooser.request.choose((asking.item as FileDialog).selectedFiles)
        onRejected: chooser.request.cancel()
        sourceComponent: FileDialog {
            objectName: "fileDialog"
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
        }
    }
}
