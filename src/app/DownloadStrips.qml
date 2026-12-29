// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQuick.Dialogs
import QtQuick.Templates as T
import Wakaba.Engine
import Wakaba.Ui

// The downloads of a window, one strip each. When there are many, they scroll.
Item {
    id: strips

    required property DownloadList downloads
    property color actionFill

    // One of them, with what the list says about it.
    component Strip: DownloadStrip {
        required property var model

        width: parent?.width ?? 0
        phase: model.phase
        fileName: model.fileName
        folders: model.folders
        size: model.size
        progress: model.progress
        path: model.path
        problem: model.problem
        canStop: model.canStop
        // Not a binding, which would end when a folder is chosen in the strip.
        Component.onCompleted: folder = model.folder
    }

    // The one that asked for another folder.
    property Strip choosing: null

    // Switching profiles leaves downloads running, but not a transient chooser.
    function closeChooser() {
        choosing = null
    }

    // The last one in view is cut in half, which says that there are more.
    readonly property int mostShown: 200

    // What is new is at the end, and may be a question.
    function showNewest() {
        column.forceLayout()
        area.contentY = Math.max(0, column.height - height)
    }

    width: parent?.width ?? 0
    height: Math.min(column.height, mostShown)

    Flickable {
        id: area

        anchors.fill: parent
        contentHeight: column.height
        interactive: contentHeight > height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        pixelAligned: true
        T.ScrollBar.vertical: ThinScrollBar {}

        Scrolling {
            target: area
        }
        Column {
            id: column

            width: area.width

            Repeater {
                model: strips.downloads
                onItemAdded: Qt.callLater(strips.showNewest)

                Strip {
                    id: strip

                    actionFill: strips.actionFill
                    onSaveRequested: (fileName, folder) =>
                        strips.downloads.save(model.downloadId, fileName, folder)
                    onOtherFolderRequested: strips.choosing = strip
                    onCancelRequested: strips.downloads.cancel(model.downloadId)
                    onStopRequested: strips.downloads.stopAsking(model.downloadId)
                    onDismissed: strips.downloads.dismiss(model.downloadId)
                }
            }
        }
    }

    // The folder dialog of the desktop, which is only loaded once it is needed.
    Loader {
        active: strips.choosing !== null && strips.choosing.asking
        onLoaded: (item as FolderDialog).open()
        sourceComponent: FolderDialog {
            objectName: "folderDialog"
            property bool retiring: false

            function retire() {
                retiring = true
                close()
            }

            Component.onDestruction: retire()
            title: qsTr("Choose a folder to save in")
            currentFolder: StandardPaths.writableLocation(StandardPaths.HomeLocation)
            onAccepted: {
                if (!retiring) {
                    const strip = strips.choosing
                    strips.downloads.addFolder(strip.model.downloadId, selectedFolder)
                    strip.folder = strip.model.folder
                    strips.choosing = null
                }
            }
            onRejected: {
                if (!retiring)
                    strips.choosing = null
            }
        }
    }
}
