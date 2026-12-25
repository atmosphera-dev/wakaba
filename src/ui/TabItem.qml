// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Effects

// One tab: a button with its title, and one that closes it.
Item {
    id: tab

    property string title
    property string glyph: "globe"
    property bool active: false
    property alias canClose: close.enabled

    signal chosen()
    signal closeRequested()

    readonly property color ink: active ? Theme.activeTabInk : Theme.ink

    // Whether the keyboard is on one of its buttons.
    readonly property bool keyboardInside: choose.visualFocus || close.visualFocus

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

    FlatButton {
        id: choose

        anchors.left: parent.left
        width: Math.min(implicitWidth, close.x - Theme.controlGap)
        glyph: tab.glyph
        glyphSize: Theme.tabIcon
        text: tab.title
        ink: tab.ink
        Accessible.role: Accessible.PageTab
        Accessible.selected: tab.active
        onClicked: tab.chosen()
    }
    FlatButton {
        id: close

        anchors.right: parent.right
        glyph: "close"
        glyphSize: Theme.tabCloseIcon
        label: qsTr("Close %1").arg(tab.title)
        ink: tab.ink
        onClicked: tab.closeRequested()
    }
}
