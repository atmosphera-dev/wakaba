// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// One outline around the open row and the contents it reveals.
Rectangle {
    id: box

    required property real headerHeight
    color: Theme.card
    radius: Theme.matchRadius
    border.color: Theme.quietButtonBorder
    border.width: 1
    Rectangle {
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: box.border.width }
        height: box.headerHeight - box.border.width
        topLeftRadius: box.radius
        topRightRadius: box.radius
        color: Theme.current
    }
}
