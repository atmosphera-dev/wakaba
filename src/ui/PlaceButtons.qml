// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The buttons at the end of the row above the book: close the profile, and go to its
// site records and the settings.
RowLayout {
    id: buttons

    // Which of the two is shown now, if any.
    enum Place {
        None,
        Records,
        Settings
    }

    property int place: PlaceButtons.Place.None
    property bool showClose: false
    property string closeTarget
    property real labelRoom
    property bool showRecords: false
    property bool showSettings: false
    property bool showConnector: false
    property bool connectorLines: true
    // Without their texts.
    property bool compact: false

    signal profileCloseRequested()
    signal recordsRequested()
    signal settingsRequested()
    signal connectorLinesRequested(bool shown)

    component PlaceButton: FlatButton {
        property bool current: false

        ink: current ? Theme.blue : Theme.ink
        fill: current ? Theme.current : "transparent"
        Accessible.selected: current
    }

    spacing: 5

    FlatButton {
        id: closeButton

        TextMetrics {
            id: caption
            text: closeButton.label
            font: closeButton.font
        }
        visible: buttons.showClose
        glyph: "exit"
        text: buttons.compact || caption.advanceWidth > buttons.labelRoom ? "" : label
        label: qsTr("Close %1").arg(buttons.closeTarget)
        tip: text === "" ? label : ""
        onClicked: buttons.profileCloseRequested()
    }
    PlaceButton {
        visible: buttons.showRecords
        current: buttons.place === PlaceButtons.Place.Records
        glyph: "records"
        text: buttons.compact ? "" : label
        label: qsTr("Site records")
        tip: buttons.compact ? label : ""
        onClicked: buttons.recordsRequested()
    }
    FlatButton {
        visible: buttons.showConnector
        glyph: "route"
        label: buttons.connectorLines ? qsTr("Hide connector lines") : qsTr("Show connector lines")
        tip: label
        Accessible.checkable: true
        Accessible.checked: buttons.connectorLines
        ink: buttons.connectorLines ? Theme.blue : Theme.ink
        fill: buttons.connectorLines ? Theme.current : "transparent"
        onClicked: buttons.connectorLinesRequested(!buttons.connectorLines)
    }
    PlaceButton {
        visible: buttons.showSettings
        current: buttons.place === PlaceButtons.Place.Settings
        glyph: "settings"
        label: qsTr("Settings")
        onClicked: buttons.settingsRequested()
    }
}
