// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// Stands in place of the address while the site records or the settings are shown, so
// that no site can be mistaken for them.
Rectangle {
    id: row

    // Says where the way back leads.
    property alias backLabel: back.text
    property alias place: buttons.place
    property alias showClose: buttons.showClose
    property alias closeTarget: buttons.closeTarget
    property alias showRecords: buttons.showRecords
    property alias showSettings: buttons.showSettings
    property alias compact: buttons.compact

    signal backRequested()
    signal profileCloseRequested()
    signal recordsRequested()
    signal settingsRequested()

    implicitHeight: 57
    color: Theme.addressRow

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.line
    }
    RowLayout {
        anchors { fill: parent; margins: 9; leftMargin: 14; rightMargin: 14; bottomMargin: 10 }
        spacing: 5

        FlatButton {
            id: back

            Layout.fillWidth: true
            Layout.maximumWidth: implicitWidth
            glyph: "back"
            onClicked: row.backRequested()
        }
        Item {
            Layout.fillWidth: true
        }
        PlaceButtons {
            id: buttons
            labelRoom: row.width / 3

            onProfileCloseRequested: row.profileCloseRequested()
            onRecordsRequested: row.recordsRequested()
            onSettingsRequested: row.settingsRequested()
        }
    }
}
