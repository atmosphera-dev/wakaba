// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

import "Numbers.js" as Numbers

// A number that changes by dragging it sideways, one per pixel, and by typing after a click. It
// shows the value it is given and reports the one that is wanted.
//
// With the keyboard: arrows change it by one, Page Up and Page Down by ten. Enter starts typing.
Item {
    id: scrubber

    property real value: 0
    property real minimumValue: 0
    property bool changed: false
    property string label

    signal moved(real value)
    // Where in the number the cursor should be, or -1 for its end.
    signal typingWanted(real at)

    readonly property real stepSize: 1
    readonly property int reach: 6

    function change(distance: real) {
        moved(Numbers.dragged(value, distance, minimumValue))
    }

    implicitWidth: number.implicitWidth
    implicitHeight: number.implicitHeight
    baselineOffset: number.baselineOffset
    activeFocusOnTab: true
    z: activeFocus ? 1 : 0

    Accessible.role: Accessible.SpinBox
    Accessible.name: label
    Accessible.focusable: true
    Accessible.onIncreaseAction: change(stepSize)
    Accessible.onDecreaseAction: change(-stepSize)
    Keys.onUpPressed: change(1)
    Keys.onRightPressed: change(1)
    Keys.onDownPressed: change(-1)
    Keys.onLeftPressed: change(-1)
    Keys.onReturnPressed: typingWanted(-1)
    Keys.onEnterPressed: typingWanted(-1)
    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_PageUp)
            change(10)
        else if (event.key === Qt.Key_PageDown)
            change(-10)
        else
            return
        event.accepted = true
    }

    CodeText {
        id: number

        text: Numbers.written(scrubber.value)
        color: scrubber.changed ? Theme.changed : Theme.sourceInk
        Accessible.ignored: true
    }

    // The dotted line that says it can be dragged.
    Dots {
        anchors { left: parent.left; right: parent.right; top: number.baseline; topMargin: 2 }
        color: number.color
    }

    FocusRing {
        anchors.leftMargin: -5
        anchors.rightMargin: -5
        around: 0
        visible: scrubber.activeFocus
    }

    MouseArea {
        property real grabbedAt: 0
        property real grabbedValue: 0
        // A hand isn't still while it clicks.
        property bool dragging: false

        function sceneX(mouse): real {
            return mapToItem(null, mouse.x, mouse.y).x
        }

        anchors { fill: parent; leftMargin: -scrubber.reach; rightMargin: -scrubber.reach }
        cursorShape: Qt.SizeHorCursor
        preventStealing: true
        onPressed: (mouse) => {
            grabbedAt = sceneX(mouse)
            grabbedValue = scrubber.value
            dragging = false
        }
        onReleased: if (!dragging)
            scrubber.typingWanted(mouseX - scrubber.reach)
        onPositionChanged: (mouse) => {
            dragging = dragging || Math.abs(sceneX(mouse) - grabbedAt) > 2
            if (!dragging)
                return
            const value = Numbers.dragged(grabbedValue, sceneX(mouse) - grabbedAt,
                                          scrubber.minimumValue)
            if (value !== scrubber.value)
                scrubber.moved(value)
        }
    }
}
