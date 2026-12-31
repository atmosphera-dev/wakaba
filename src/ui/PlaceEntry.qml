// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

// A place of the bar in a menu, as in ProfileButton but smaller.
MenuEntry {
    id: entry

    required property url picture
    property bool locked: false
    property bool inNewWindow: false

    readonly property int pictureSize: 26

    Accessible.description: [locked ? qsTr("Locked") : "", inNewWindow ? qsTr("New window") : ""]
                            .filter((part) => part !== "").join(", ")

    symbol: Item {
        implicitWidth: entry.pictureSize
        implicitHeight: entry.pictureSize

        RoundedPicture {
            anchors.fill: parent
            source: entry.picture
            radius: Theme.profilePictureRadius * entry.pictureSize / Theme.profilePicture
            opacity: entry.locked ? Theme.lockedPictureOpacity : 1
        }
        ProfileLock {
            anchors { right: parent.right; bottom: parent.bottom; margins: -2 }
            visible: entry.locked
            transformOrigin: Item.BottomRight
            scale: 0.75
        }
    }
}
