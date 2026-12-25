// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The fold of the book. It reports where it should go; whoever places it moves it
// there.
Item {
    id: spine

    // It should be at this place in its parent.
    signal dragged(real x)
    // It should go this much further.
    signal nudged(real distance)

    readonly property real step: 16

    implicitWidth: Theme.spine
    activeFocusOnTab: true

    Accessible.role: Accessible.Splitter
    Accessible.name: qsTr("Fold between page and source")
    Accessible.focusable: true
    Accessible.onIncreaseAction: nudged(step)
    Accessible.onDecreaseAction: nudged(-step)
    Keys.onLeftPressed: nudged(-step)
    Keys.onRightPressed: nudged(step)

    Row {
        anchors.fill: parent

        Rectangle {
            width: spine.width / 2
            height: spine.height
            color: Theme.spinePage
        }
        Rectangle {
            width: spine.width / 2
            height: spine.height
            color: Theme.spineSource
        }
    }
    Item {
        id: grip

        anchors.horizontalCenter: parent.horizontalCenter
        // On a whole pixel, so that its ends are sharp.
        y: Math.ceil((parent.height - height) / 2)
        width: 5
        height: 43

        Rectangle {
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
            width: 1
            color: Theme.spineGrip
        }
        Rectangle {
            anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
            width: 1
            color: Theme.spineGrip
        }
        FocusRing {
            around: 0
            visible: spine.activeFocus
        }
    }

    MouseArea {
        property real grabbedAt: 0

        anchors.fill: parent
        cursorShape: Qt.SplitHCursor
        preventStealing: true
        onPressed: (mouse) => grabbedAt = mouse.x
        // A place and not a distance: the spine may not have followed the last
        // move yet.
        onPositionChanged: (mouse) => spine.dragged(spine.x + mouse.x - grabbedAt)
    }
}
