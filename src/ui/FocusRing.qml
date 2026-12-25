// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The ring around the control that the keyboard works on. Fills its parent and
// is drawn around it.
Rectangle {
    id: ring

    // The corner radius of the control.
    property real around: Theme.controlRadius

    readonly property int gap: 2
    readonly property int thickness: 3

    anchors.fill: parent
    anchors.margins: -(gap + thickness)
    radius: around + gap + thickness
    color: "transparent"
    border.width: thickness
    border.color: Theme.focus

    Rectangle {
        anchors.fill: parent
        anchors.margins: ring.thickness
        radius: ring.around + ring.gap
        color: "transparent"
        border.width: ring.gap
        border.color: Theme.focusGap
    }
}
