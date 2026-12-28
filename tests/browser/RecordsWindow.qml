// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui
import Wakaba.Window

// The production page components, without either browser window.
Window {
    id: window
    required property SiteRecordsModel records
    required property ProfileSettingsEditor settings
    property bool showSettings: false
    property alias recordsPage: recordsPage
    property alias settingsPage: settingsPage

    width: 1440
    height: 900
    color: Theme.leafPage
    palette.text: Theme.ink
    ProfileRecordsPage {
        id: recordsPage
        anchors.fill: parent
        controller: window.records
        handle: "school"
        visible: !window.showSettings
    }
    ProfileSettingsPage {
        id: settingsPage
        anchors.fill: parent
        controller: window.settings
        handle: "school"
        visible: window.showSettings
    }
}
