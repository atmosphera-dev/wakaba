// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Tells whether the mouse is pressed on something, and leaves the press to that. Lies
// above it, to know before the press moves the focus.
Item {
    readonly property alias pressed: point.active

    PointHandler {
        id: point

        acceptedButtons: Qt.AllButtons
    }
}
