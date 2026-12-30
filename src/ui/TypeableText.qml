// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Words in a style that can be typed anew, after a click or with Enter.
Item {
    id: words

    property alias text: shown.text
    property bool changed: false
    property string label

    // Where in the text the cursor should be, or -1 for its end.
    signal typingWanted(real at)

    implicitWidth: shown.implicitWidth
    implicitHeight: shown.implicitHeight
    baselineOffset: shown.baselineOffset
    activeFocusOnTab: true
    z: activeFocus ? 1 : 0

    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.description: text
    Accessible.focusable: true
    Accessible.onPressAction: typingWanted(-1)
    Keys.onReturnPressed: typingWanted(-1)
    Keys.onEnterPressed: typingWanted(-1)

    CodeText {
        id: shown

        width: parent.width
        elide: Text.ElideRight
        color: words.changed ? Theme.changed : Theme.sourceInk
        Accessible.ignored: true
    }
    Dots {
        anchors { left: parent.left; right: parent.right; top: shown.baseline; topMargin: 2 }
        color: shown.color
    }
    FocusRing {
        anchors.leftMargin: -5
        anchors.rightMargin: -5
        around: 0
        visible: words.activeFocus
    }
    HoverHandler {
        cursorShape: Qt.IBeamCursor
    }
    TapHandler {
        onTapped: (point) => words.typingWanted(point.position.x)
    }
}
