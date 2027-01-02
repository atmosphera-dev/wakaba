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
    homeDomains: settings?.homeDomains ?? false
    // Observe this value alone. Other settings must not undo a local menu choice.
    readonly property var sourcePreference: !settings ? computer.showSource
                                            : settings.available ? settings.showSource : null
    function applySourcePreference() {
        if (sourcePreference !== null)
            beginWithSource(sourcePreference)
    }
    Component.onCompleted: applySourcePreference()
    onSourcePreferenceChanged: applySourcePreference()
}
