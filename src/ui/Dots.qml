// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The dotted line under what can be changed.
Row {
    id: dots

    property color color: Theme.sourceInk

    height: 2
    clip: true
    spacing: 2

    Repeater {
        model: Math.ceil(dots.width / 4)

        Rectangle {
            width: 2
            height: 2
            color: dots.color
        }
    }
}
