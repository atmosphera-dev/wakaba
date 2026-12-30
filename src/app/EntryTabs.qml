// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Window

// The tabs of one place that is open in a window; see WindowEntries. What belongs to its
// profile is null for Guest and No profile.
BrowsingOwner {
    id: tabs

    required property real entryId
    required property SiteRecordsModel records
    required property ProfileSettingsEditor settings
    required property ComputerSettings computer
    property bool begun: false

    // The setting is only for the beginning. Later the menu decides.
    function begin() {
        if (begun || settings && !settings.available)
            return
        begun = true
        beginWithSource((settings ?? computer).showSource)
    }

    Component.onCompleted: begin()
    Connections {
        target: tabs.settings

        function onChanged() { tabs.begin() }
    }
}
