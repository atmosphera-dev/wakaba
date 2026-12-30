// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// A setting or group with choices below it.
T.Button {
    id: link

    property string glyph
    // What is chosen now, if it is one setting.
    property string value
    // Whether its choices are shown.
    property bool chosen: false
    property bool framed: true

    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: 62
    leftPadding: 16
    rightPadding: 16
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true
    z: visualFocus ? 1 : 0
    Layout.fillWidth: true
    Accessible.name: text
    Accessible.description: value
    Accessible.selected: chosen
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: Theme.matchRadius
        color: !link.framed ? "transparent" : link.chosen ? Theme.current : Theme.card
        border.width: link.framed ? 1 : 0
        border.color: Theme.quietButtonBorder

        FocusRing {
            visible: link.visualFocus
        }
    }
    contentItem: RowLayout {
        spacing: 10

        Icon {
            visible: link.glyph !== ""
            name: link.glyph
        }
        UiText {
            text: link.text
            font: Theme.linkFont
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        UiText {
            visible: text !== ""
            text: link.value
            font: Theme.linkFont
            Layout.rightMargin: 4
        }
        Icon {
            name: link.chosen ? "up" : "down"
        }
    }
}
