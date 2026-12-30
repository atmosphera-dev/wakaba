// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Templates as T

// Mixes a color from red, green and blue. It shows the color it is given and
// reports the wanted one at every step. Escape, the X and a press elsewhere close
// it; a press on its parent, the swatch it belongs to, doesn't.
T.Popup {
    id: mixer

    property color color

    // Why it opens: Qt.TabFocusReason when the keyboard did it.
    property int openReason: Qt.OtherFocusReason

    signal moved(color color)
    // About to close on purpose, so the keyboard goes back to where it came from.
    signal finished()

    // Whether the mouse is on it. What is below it then isn't meant when it closes.
    readonly property alias hovered: mouse.hovered

    function finish() {
        finished()
        close()
    }

    width: 376
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
    topPadding: 9
    bottomPadding: 15
    horizontalPadding: 17
    margins: 4
    focus: true
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent
    onOpened: red.focusSlider(openReason)

    background: Item {
        MultiEffect {
            anchors.fill: plate
            source: plate
            shadowEnabled: true
            shadowColor: Theme.activeTabShadow
            shadowOpacity: 0.13
            shadowVerticalOffset: 4
            blurMax: 15
            shadowBlur: 1
        }
        Rectangle {
            id: plate

            anchors.fill: parent
            radius: 12
            color: Theme.mixer
            border.width: 1
            border.color: Theme.stylesLine
        }
    }

    contentItem: ColumnLayout {
        spacing: 0
        Accessible.role: Accessible.Dialog
        Accessible.name: title.text
        Keys.onEscapePressed: mixer.finish()

        // On all of it, and not only on what is in it.
        HoverHandler {
            id: mouse

            parent: mixer.contentItem.parent
        }

        RowLayout {
            spacing: 10

            Rectangle {
                color: mixer.color
                radius: 4
                border.width: 1
                border.color: Theme.swatchBorder
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
            }
            UiText {
                id: title

                text: qsTr("Mix a color")
                font: Theme.noticeFont
                color: Theme.sourceInk
                Layout.fillWidth: true
            }
            FlatButton {
                text: "X"
                label: qsTr("Close color mixer")
                ink: Theme.sourceInk
                onClicked: mixer.finish()
            }
        }
        ColorSlider {
            id: red

            channel: 0
            name: qsTr("Red")
            color: mixer.color
            Layout.fillWidth: true
            Layout.preferredHeight: 37
            onMoved: (color) => mixer.moved(color)
        }
        ColorSlider {
            channel: 1
            name: qsTr("Green")
            color: mixer.color
            Layout.fillWidth: true
            Layout.preferredHeight: 37
            onMoved: (color) => mixer.moved(color)
        }
        ColorSlider {
            channel: 2
            name: qsTr("Blue")
            color: mixer.color
            Layout.fillWidth: true
            Layout.preferredHeight: 37
            onMoved: (color) => mixer.moved(color)
        }
    }
}
