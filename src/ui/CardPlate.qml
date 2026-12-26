// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Effects

// What a card or a menu lies on: a white plate with a soft shadow.
Item {
    property alias radius: plate.radius

    MultiEffect {
        anchors.fill: plate
        source: plate
        shadowEnabled: true
        shadowColor: Theme.cardShadow
        shadowOpacity: 0.13
        shadowVerticalOffset: 4
        blurMax: 15
        shadowBlur: 1
    }
    Rectangle {
        id: plate

        anchors.fill: parent
        radius: Theme.cardRadius
        color: Theme.card
        border.width: 1
        border.color: Theme.cardBorder
    }
}
