// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// Shown only while there is something to scroll.
T.ScrollBar {
    id: bar

    implicitWidth: 10
    padding: 2
    minimumSize: 0.05
    visible: size < 1

    contentItem: Rectangle {
        radius: width / 2
        color: Theme.scrollHandle
        opacity: bar.pressed || bar.hovered ? 1 : 0.6
    }
}
