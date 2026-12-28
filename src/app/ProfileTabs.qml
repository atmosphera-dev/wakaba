// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import Wakaba.Window

// The context is borrowed from the backend for this exact unlock generation.
// Destroying this owner destroys its pages, readers, downloads and UI snapshots.
BrowsingOwner {
    tabs.keepLastTab: true
    required property string profileId
    required property string generation
    required property SiteRecordsModel records
    required property ProfileSettingsEditor settings
}
