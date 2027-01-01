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
    // Whether its page waits for an answer. The active one shows its question itself.
    property bool asking: false
    property alias canClose: close.enabled
    // With less room around the icon and the title.
    property bool compact: false

    signal chosen()
    signal closeRequested()
    // The mouse drags the tab and is here now.
    signal dragged(point scenePosition)

    readonly property color ink: active ? Theme.activeTabInk : Theme.ink

    // As wide as needed for the whole title.
    readonly property real naturalWidth: Math.ceil(choose.implicitWidth + close.implicitWidth)
    // Whether the keyboard is on one of its buttons.
    readonly property bool keyboardInside: choose.visualFocus || close.visualFocus

    implicitWidth: Theme.tab
    implicitHeight: Theme.control
    opacity: mover.active ? 0.75 : 1

    DragHandler {
        id: mover

        // The tab goes from place to place in the row and not freely.
        target: null
        yAxis.enabled: false
        // Fingers scroll the row where it is too long. For the mouse there is the wheel.
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        grabPermissions: PointerHandler.CanTakeOverFromAnything
        onCentroidChanged: if (active)
            tab.dragged(centroid.scenePosition)
        onActiveChanged: if (active)
            tab.chosen()
    }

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
        width: Math.min(implicitWidth, close.x - (tab.compact ? 0 : 4))
        horizontalPadding: tab.compact ? 4 : Theme.controlPadding
        gap: tab.compact ? 4 : Theme.controlGap
        glyph: tab.asking && !tab.active ? "question" : tab.glyph
        glyphSize: Theme.tabIcon
        text: tab.title
        ink: tab.ink
        Accessible.role: Accessible.PageTab
        Accessible.selected: tab.active
        Accessible.description: tab.asking ? qsTr("Asks you something") : ""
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
