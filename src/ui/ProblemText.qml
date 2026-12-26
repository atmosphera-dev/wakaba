// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// Says what is wrong, right where it is wrong. Without a text it takes no room.
UiText {
    // Tells it to assistive programs, too.
    function announce() {
        Accessible.announce(text, Accessible.Assertive)
    }

    visible: text !== ""
    font: Theme.problemFont
    color: Theme.danger
    wrapMode: Text.Wrap
    lineHeight: 21
    lineHeightMode: Text.FixedHeight
    Layout.fillWidth: true
    Accessible.role: Accessible.AlertMessage
    Accessible.name: text
}
