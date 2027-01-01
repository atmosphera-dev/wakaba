// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// Remembers what has the keyboard before a popup takes it, and gives it back afterwards.
// Qt only does that for some windows.
QtObject {
    property Item keeper: null
    // Whether it was marked as used with the keyboard.
    property bool marked: false

    // To be called with any item of the window.
    function note(item: Item) {
        keeper = item?.Window.activeFocusItem ?? null
        marked = (keeper as T.Control)?.visualFocus ?? false
    }
    function giveBack() {
        const reason = marked ? Qt.TabFocusReason : Qt.PopupFocusReason
        keeper?.forceActiveFocus(reason)
        // Qt may have returned focus already. forceActiveFocus then does nothing,
        // including leaving the popup's focus reason on the control.
        const control = keeper as T.Control
        if (control)
            control.focusReason = reason
        keeper = null
    }
}
