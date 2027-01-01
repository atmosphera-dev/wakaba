// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// A button that looks like an underlined word among other words.
T.Button {
    id: button

    font: Theme.changeFont
    // The room around the text is there for pointing, not to be seen.
    rightPadding: 6
    verticalPadding: 3
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true
    Accessible.name: text
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    contentItem: UiText {
        id: words

        text: button.text
        font: button.font
        color: Theme.undo
        verticalAlignment: Text.AlignVCenter

        Rectangle {
            anchors {
                left: parent.left
                right: parent.right
                top: parent.baseline
                topMargin: 1
            }
            height: 1
            color: words.color
        }
        FocusRing {
            around: 0
            visible: button.visualFocus
        }
    }
}
