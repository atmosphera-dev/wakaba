// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// The column with the brand and the password profiles. The model has the roles
// handle, picture and locked.
Rectangle {
    id: column

    property alias profiles: list.model
    // The handle of the profile whose tabs are shown.
    property string selected

    signal profileChosen(string handle)
    signal addRequested()
    signal lockAllRequested()
    signal guestWindowRequested()
    signal noProfileWindowRequested()

    implicitWidth: Theme.profileColumn
    color: Theme.baseColor(Theme.WindowKind.Profiles)

    Rectangle {
        anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
        width: 1
        color: Theme.line
    }

    ColumnLayout {
        anchors { fill: parent; leftMargin: 9; rightMargin: 10; bottomMargin: 12 }
        spacing: 7

        Brand {
            Layout.preferredHeight: 49
            Layout.alignment: Qt.AlignHCenter
        }

        RowLayout {
            spacing: Theme.controlGap
            Layout.leftMargin: 7

            UiText {
                text: qsTr("Password profiles")
                font: Theme.columnHeadingFont
                lineHeight: 16
                lineHeightMode: Text.FixedHeight
                wrapMode: Text.Wrap
                Layout.preferredHeight: lineCount * lineHeight
                Layout.fillWidth: true
            }
            FlatButton {
                glyph: "add"
                label: qsTr("Add profile")
                onClicked: column.addRequested()
            }
        }

        ScrollArea {
            id: area

            vertical: true
            contentLength: rows.implicitHeight
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: Math.min(contentLength, 60)
            Layout.preferredHeight: contentLength
            Layout.maximumHeight: contentLength
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Password profiles")

            Column {
                id: rows

                width: parent.width
                spacing: 7

                Repeater {
                    id: list

                    ProfileButton {
                        width: rows.width
                        selected: handle === column.selected
                        onClicked: column.profileChosen(handle)
                        onVisualFocusChanged: if (visualFocus)
                            area.show(y, height)
                        onSelectedChanged: if (selected)
                            Qt.callLater(() => area.show(y, height))
                    }
                }
            }
        }

        FlatButton {
            glyph: "lock"
            text: qsTr("Lock all")
            Layout.fillWidth: true
            onClicked: column.lockAllRequested()
        }

        Item {
            Layout.fillHeight: true
        }

        Rectangle {
            color: Theme.line
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.bottomMargin: 5
        }
        FlatButton {
            glyph: "guest"
            text: qsTr("New guest window")
            stacked: true
            horizontalPadding: 6
            verticalPadding: 6
            Layout.fillWidth: true
            Layout.bottomMargin: 1
            onClicked: column.guestWindowRequested()
        }
        FlatButton {
            glyph: "noProfile"
            text: qsTr("New no-profile window")
            stacked: true
            horizontalPadding: 6
            verticalPadding: 6
            Layout.fillWidth: true
            onClicked: column.noProfileWindowRequested()
        }
    }
}
