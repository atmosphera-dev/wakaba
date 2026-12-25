// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Engine

// A web page, or a message when it stopped working.
FocusScope {
    id: page

    property alias context: pageView.context
    property alias address: pageView.address
    readonly property alias view: pageView

    PageView {
        id: pageView

        anchors.fill: parent
        focus: !pageView.stopped
    }

    Rectangle {
        anchors.fill: parent
        visible: pageView.stopped
        color: "white"

        Column {
            anchors.centerIn: parent
            spacing: 16

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("This page stopped working")
                font.pixelSize: 20
                color: "black"
            }

            Rectangle {
                id: reloadButton

                objectName: "reloadStoppedPage"
                anchors.horizontalCenter: parent.horizontalCenter
                width: reloadText.implicitWidth + 32
                height: reloadText.implicitHeight + 16
                radius: 6
                color: reloadTap.pressed ? "#d0d0d0" : "#e8e8e8"
                border.width: activeFocus ? 2 : 1
                border.color: activeFocus ? "black" : "#808080"
                focus: pageView.stopped

                Accessible.role: Accessible.Button
                Accessible.name: reloadText.text
                Accessible.onPressAction: pageView.reload()
                Keys.onReturnPressed: pageView.reload()
                Keys.onEnterPressed: pageView.reload()
                Keys.onSpacePressed: pageView.reload()

                Text {
                    id: reloadText

                    anchors.centerIn: parent
                    text: qsTr("Reload")
                    font.pixelSize: 16
                    color: "black"
                }

                TapHandler {
                    id: reloadTap

                    onTapped: pageView.reload()
                }
            }
        }
    }
}
