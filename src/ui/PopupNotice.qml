// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// Says that the site wanted to open another page, and lets the kid decide.
Rectangle {
    id: bar

    property color actionFill: Theme.deepColor(Theme.WindowKind.Profiles)

    signal openRequested()
    signal dismissed()

    implicitHeight: content.implicitHeight + 13
    color: Theme.notice

    RowLayout {
        id: content

        anchors { fill: parent; leftMargin: 20; rightMargin: 20; topMargin: 6; bottomMargin: 7 }
        spacing: Theme.controlGap

        Icon {
            name: "popup"
        }
        UiText {
            text: qsTr("This site tried to open another page")
            font: Theme.noticeFont
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        FlatButton {
            text: qsTr("Open")
            ink: Theme.onDeep
            fill: bar.actionFill
            horizontalPadding: 22
            onClicked: bar.openRequested()
        }
        FlatButton {
            glyph: "close"
            label: qsTr("Dismiss")
            onClicked: bar.dismissed()
        }
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.line
    }
}
