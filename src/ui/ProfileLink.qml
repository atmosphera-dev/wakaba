// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

T.Button {
    id: link
    required property string summary

    horizontalPadding: 18
    verticalPadding: 15
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    Layout.fillWidth: true
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true
    Accessible.name: text
    Accessible.description: summary
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()
    ProfileNavigationPress {}
    background: Rectangle {
        radius: Theme.controlRadius
        color: link.hovered || link.down ? Theme.current : "transparent"
        FocusRing { visible: link.visualFocus }
    }
    contentItem: RowLayout {
        spacing: 12
        ColumnLayout {
            spacing: 3
            Layout.fillWidth: true
            UiText {
                text: link.text
                font: Theme.leafStrongFont
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                Accessible.ignored: true
            }
            UiText {
                text: link.summary
                font: Theme.leafNoteFont
                color: Theme.noteInk
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                Accessible.ignored: true
            }
        }
        Icon {
            name: "down"
            rotation: -90
            color: Theme.blue
        }
    }
}
