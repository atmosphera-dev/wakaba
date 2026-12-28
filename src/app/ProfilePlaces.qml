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
    required property string closeLabel

    signal closeRequested()

    ProfileRecordsPage {
        anchors.fill: parent
        visible: places.place === PlaceButtons.Place.Records
        controller: places.records
        handle: places.handle
        closeLabel: places.closeLabel
        onCloseRequested: places.closeRequested()
    }
    ProfileSettingsPage {
        anchors.fill: parent
        visible: places.place === PlaceButtons.Place.Settings
        controller: places.settings
        handle: places.handle
        closeLabel: places.closeLabel
        onCloseRequested: places.closeRequested()
    }
}
