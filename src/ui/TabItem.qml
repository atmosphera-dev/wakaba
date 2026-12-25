// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts

// One tab: a button with its title, and one that closes it.
Item {
    id: tab

    property string title
    property string glyph: "globe"
    property bool active: false

    signal chosen()
    signal closeRequested()

    readonly property color ink: active ? Theme.activeTabInk : Theme.ink

    implicitWidth: Theme.tab
    implicitHeight: Theme.control

    MultiEffect {
        anchors.fill: plate
        visible: tab.active
        source: plate
        shadowEnabled: true
        shadowColor: Theme.activeTabShadow
        shadowOpacity: Theme.activeTabShadowOpacity
        shadowVerticalOffset: 1
        blurMax: 4
        shadowBlur: 1
    }
    Rectangle {
        id: plate

        anchors.fill: parent
        visible: tab.active
        radius: Theme.tabRadius
        color: Theme.activeTab
    }

    RowLayout {
        anchors.fill: parent
        spacing: Theme.controlGap

        FlatButton {
            id: choose

            glyph: tab.glyph
            glyphSize: Theme.tabIcon
            text: tab.title
            ink: tab.ink
            Accessible.role: Accessible.PageTab
            Accessible.selected: tab.active
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.maximumWidth: implicitWidth
            onClicked: tab.chosen()
        }
        Item {
            Layout.fillWidth: true
        }
        FlatButton {
            glyph: "close"
            glyphSize: Theme.tabCloseIcon
            label: qsTr("Close %1").arg(tab.title)
            ink: tab.ink
            onClicked: tab.closeRequested()
        }
    }
}
