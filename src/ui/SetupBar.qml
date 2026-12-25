// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The bar above the first start and above a new profile.
Rectangle {
    id: bar

    // Whether there are no profiles, which it then says.
    property bool empty: true

    implicitHeight: 51
    color: Theme.addressRow

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.line
    }
    RowLayout {
        anchors { fill: parent; leftMargin: 14; rightMargin: 14; bottomMargin: 1 }
        spacing: 5

        Brand {}
        Item {
            Layout.fillWidth: true
        }
        Icon {
            visible: bar.empty
            name: "lock"
        }
        UiText {
            visible: bar.empty
            text: qsTr("No profiles yet")
            font: Theme.noticeFont
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
    }
}
