// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

// The places of the bar in one ordered list. Keep each entry alive when
// its selection or lock state changes, so the keyboard stays on its button.
QtObject {
    id: entries

    // Which one is selected, or -1 for none.
    property int kind: Theme.WindowKind.Profiles
    property string selectedProfile
    property var profiles
    property string guestIcon: Theme.defaultIcon(Theme.WindowKind.Guest)
    property string noProfileIcon: Theme.defaultIcon(Theme.WindowKind.NoProfile)

    component Mode: QtObject {
        required property int kind
        required property string name
        required property string icon
        readonly property bool selected: entries.kind === kind
        readonly property bool locked: false
        readonly property int lockProgress: ProfileButton.LockProgress.Done
        readonly property url picture: ProfileIcons.picture(icon, Theme.profilePicture)
    }

    readonly property Mode noProfile: Mode {
        kind: Theme.WindowKind.NoProfile
        name: qsTr("No profile")
        icon: entries.noProfileIcon
    }
    readonly property Mode guest: Mode {
        kind: Theme.WindowKind.Guest
        name: qsTr("Guest")
        icon: entries.guestIcon
    }
    readonly property Instantiator passwords: Instantiator {
        model: entries.profiles ?? null
        delegate: QtObject {
            required property string handle
            required property var model
            readonly property url picture: Theme.profileImage(model.iconId ?? "", model.picture, Theme.profilePicture)
            required property bool locked
            required property int lockProgress
            readonly property int kind: Theme.WindowKind.Profiles
            readonly property string name: handle
            readonly property bool selected: entries.kind === kind && entries.selectedProfile === handle
        }
    }
    readonly property var list: {
        const rows = [noProfile, guest]
        for (let i = 0; i < passwords.count; ++i)
            rows.push(passwords.objectAt(i))
        return rows
    }
}
