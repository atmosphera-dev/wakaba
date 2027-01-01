// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// A line that explains the kind of window.
Rectangle {
    id: bar

    property alias text: words.text

    implicitHeight: Math.max(41, words.implicitHeight + 13)
    color: Theme.info

    UiText {
        id: words

        anchors { fill: parent; leftMargin: 20; rightMargin: 20; bottomMargin: 1 }
        font: Theme.noticeFont
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.line
    }
}
