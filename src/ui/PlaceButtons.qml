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
    property bool showRecords: false
    property bool showSettings: false
    // Without their texts.
    property bool compact: false

    signal profileCloseRequested()
    signal recordsRequested()
    signal settingsRequested()

    component PlaceButton: FlatButton {
        property bool current: false

        ink: current ? Theme.deepColor(Theme.WindowKind.Profiles) : Theme.ink
        fill: current ? Theme.current : "transparent"
        Accessible.selected: current
    }

    spacing: 5

    FlatButton {
        visible: buttons.showClose
        glyph: "exit"
        text: buttons.compact ? "" : label
        label: qsTr("Close")
        tip: buttons.compact ? label : ""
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
    PlaceButton {
        visible: buttons.showSettings
        current: buttons.place === PlaceButtons.Place.Settings
        glyph: "settings"
        label: qsTr("Settings")
        onClicked: buttons.settingsRequested()
    }
}
