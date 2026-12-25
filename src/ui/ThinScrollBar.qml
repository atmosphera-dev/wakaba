// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// Shown only while there is something to scroll.
T.ScrollBar {
    id: bar

    // Across, with the room around the handle.
    property int thickness: 10

    implicitWidth: thickness
    implicitHeight: thickness
    padding: Math.floor(thickness / 5)
    minimumSize: 0.05
    visible: size < 1

    contentItem: Rectangle {
        radius: Math.min(width, height) / 2
        color: Theme.scrollHandle
        opacity: bar.pressed || bar.hovered ? 1 : 0.6
    }
}
