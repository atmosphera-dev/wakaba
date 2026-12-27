// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// Separates groups of entries in a PlainMenu.
T.MenuSeparator {
    // One that isn't offered takes no room.
    property bool offered: true

    implicitWidth: Theme.menuWidth
    implicitHeight: 11
    visible: offered
    height: offered ? implicitHeight : 0
    contentItem: Item {
        Rectangle {
            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
            height: 1
            color: Theme.line
        }
    }
}
