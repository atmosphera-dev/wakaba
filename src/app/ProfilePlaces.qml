// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui
import Wakaba.Window

// One shared presentation, with explicit inputs from the selected unlock.
Item {
    id: places

    required property SiteRecordsModel records
    required property ProfileSettingsEditor settings
    required property int place
    required property string handle
    property bool showSource: true
    signal sourceRequested(bool shown)
    signal pickerRequested()

    ProfileRecordsPage {
        anchors.fill: parent
        visible: places.place === PlaceButtons.Place.Records
        controller: places.records
        handle: places.handle
    }
    ProfileSettingsPage {
        anchors.fill: parent
        visible: places.place === PlaceButtons.Place.Settings
        controller: places.settings
        showSource: places.showSource
        onPickerRequested: places.pickerRequested()
        onSourceRequested: (shown) => places.sourceRequested(shown)
        handle: places.handle
    }
}
