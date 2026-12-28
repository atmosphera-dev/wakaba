// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// Says that the messages of a page are stopped, but the page can't be used yet. Lies over the
// page's half only.
Item {
    onVisibleChanged: if (visible)
        Accessible.announce(heading.text + " " + words.text, Accessible.Polite)

    Rectangle {
        anchors.fill: parent
        color: Theme.veil

        // The page stands still, so it gets nothing.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            onWheel: (wheel) => wheel.accepted = true
        }
    }

    CardPlate {
        readonly property real side: Math.min(24, parent.width / 20)

        x: Math.round((parent.width - width) / 2)
        y: Math.round(side)
        width: Math.min(Theme.cardWidth, parent.width - 2 * side)
        height: content.implicitHeight + 2 * Theme.cardPadding
        Accessible.role: Accessible.Dialog
        Accessible.name: heading.text

        ColumnLayout {
            id: content

            anchors { fill: parent; margins: Theme.cardPadding }
            spacing: 10

            RowLayout {
                spacing: 10

                Icon {
                    name: "globe"
                    Layout.alignment: Qt.AlignTop
                }
                UiText {
                    id: heading

                    text: qsTr("The messages are stopped")
                    font: Theme.noticeFont
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
            }
            UiText {
                id: words

                text: qsTr("This page is still busy.")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
        }
    }
}
