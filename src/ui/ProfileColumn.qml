// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry

// A single list of choices. The owner decides what choosing one means.
Rectangle {
    id: column

    required property var entries
    property bool canLockAll: false
    property color selectedFill: Theme.deepColor(Theme.WindowKind.Profiles)

    signal chosen(int kind, string name)
    signal addRequested()
    signal lockAllRequested()

    implicitWidth: Theme.profileColumn
    color: Theme.baseColor(Theme.WindowKind.Profiles)

    Rectangle {
        anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
        width: 1
        color: Theme.line
    }

    ColumnLayout {
        anchors { fill: parent; leftMargin: 7; rightMargin: 7; bottomMargin: 9 }
        spacing: 7

        Brand {
            slim: true
            Layout.preferredHeight: 49
            Layout.alignment: Qt.AlignHCenter
        }

        ScrollArea {
            id: area

            function revealSelection() {
                for (let i = 0; i < list.count; ++i) {
                    const tile = list.itemAt(i) as ProfileButton
                    if (tile?.selected)
                        show(tile.y, tile.height)
                }
                revealFocus()
            }
            onHeightChanged: Qt.callLater(revealSelection)
            onFocusedChanged: if (!focused || !Geometry.isInside(focused, rows))
                                  Qt.callLater(revealSelection)
            vertical: true
            contentLength: rows.implicitHeight
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.maximumHeight: contentLength
            Layout.preferredHeight: contentLength
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Profiles")

            Column {
                id: rows

                width: parent.width
                spacing: 7
                onImplicitHeightChanged: Qt.callLater(area.revealSelection)

                Repeater {
                    id: list

                    model: column.entries
                    ProfileButton {
                        id: profile

                        required property var modelData

                        handle: modelData.name
                        picture: modelData.picture
                        passwordProfile: modelData.kind === Theme.WindowKind.Profiles
                        locked: modelData.locked
                        lockProgress: modelData.lockProgress
                        selected: modelData.selected
                        selectedFill: column.selectedFill
                        onClicked: column.chosen(modelData.kind, handle)
                        onSelectedChanged: if (selected)
                                               Qt.callLater(area.revealSelection)
                    }
                }
            }
        }

        FlatButton {
            glyph: "add"
            label: qsTr("Add profile")
            tip: label
            Layout.preferredWidth: Theme.profileTile
            Layout.preferredHeight: Theme.profileTile
            onClicked: column.addRequested()
        }
        Item {
            Layout.fillHeight: true
            Layout.preferredHeight: 0
        }
        Rectangle {
            visible: column.canLockAll
            color: Theme.line
            Layout.fillWidth: true
            Layout.preferredHeight: 1
        }
        FlatButton {
            visible: column.canLockAll
            glyph: "lock"
            label: qsTr("Lock all")
            tip: label
            Layout.preferredWidth: Theme.profileTile
            Layout.preferredHeight: Theme.profileTile
            onClicked: column.lockAllRequested()
        }
    }
}
