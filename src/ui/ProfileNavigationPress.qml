// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// A click on the already focused button doesn't move focus, so Qt otherwise
// leaves the keyboard reason in place for the next page.
PointHandler {
    readonly property T.Control button: parent as T.Control

    onActiveChanged: if (active && button.activeFocus)
        button.focusReason = Qt.MouseFocusReason
}
