// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// A short explanation under a control, after resting on it.
T.ToolTip {
    id: tip

    property bool shown: false

    visible: shown && text !== ""
    delay: 700
    y: parent ? parent.height + 6 : 0
    margins: 6
    padding: 8
    implicitWidth: Math.min(320, words.implicitWidth + 2 * padding)
    implicitHeight: words.implicitHeight + 2 * padding
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent

    contentItem: UiText {
        id: words

        text: tip.text
        font: Theme.profileStateFont
        color: Theme.onDeep
        wrapMode: Text.Wrap
    }
    background: Rectangle {
        radius: Theme.controlRadius
        color: Theme.ink
    }
}
