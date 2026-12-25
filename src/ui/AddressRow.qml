// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// Moving through pages, the address, and what else the window offers.
Rectangle {
    id: row

    property alias address: field.address
    property alias canGoBack: back.enabled
    property alias canGoForward: forward.enabled
    property bool showLock: false
    property bool showRecords: false
    property bool showSettings: false
    // Buttons without their texts.
    property bool compact: false

    signal backRequested()
    signal forwardRequested()
    signal reloadRequested()
    signal addressEntered(string text)
    signal lockRequested()
    signal recordsRequested()
    signal settingsRequested()

    function focusAddress(reason: int) {
        field.forceActiveFocus(reason)
    }

    implicitHeight: content.implicitHeight + 19
    color: Theme.addressRow

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.line
    }

    RowLayout {
        id: content

        anchors { fill: parent; margins: 9; leftMargin: 14; rightMargin: 14; bottomMargin: 10 }
        spacing: 5

        FlatButton {
            id: back

            glyph: "back"
            label: qsTr("Back")
            onClicked: row.backRequested()
        }
        FlatButton {
            id: forward

            glyph: "forward"
            label: qsTr("Forward")
            onClicked: row.forwardRequested()
        }
        FlatButton {
            glyph: "reload"
            label: qsTr("Reload")
            onClicked: row.reloadRequested()
        }
        AddressField {
            id: field

            Layout.fillWidth: true
            Layout.minimumWidth: 120
            Layout.leftMargin: 9
            Layout.rightMargin: 9
            onEntered: (text) => row.addressEntered(text)
        }
        FlatButton {
            visible: row.showLock
            glyph: "lock"
            text: row.compact ? "" : label
            label: qsTr("Lock")
            tip: row.compact ? label : ""
            onClicked: row.lockRequested()
        }
        FlatButton {
            visible: row.showRecords
            glyph: "records"
            text: row.compact ? "" : label
            label: qsTr("Site records")
            tip: row.compact ? label : ""
            onClicked: row.recordsRequested()
        }
        FlatButton {
            visible: row.showSettings
            glyph: "settings"
            label: qsTr("Settings")
            onClicked: row.settingsRequested()
        }
    }
}
