// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry

// What is on a leaf, from top to bottom. It scrolls when it is too long, also to
// the control that gets the keyboard focus.
Item {
    id: leaf

    default property alias content: column.data
    // The widest it gets; it is then in the middle of the leaf. 0 for no limit.
    property int widest: 0
    property int margin: Theme.leafMargin
    property bool centered: false
    property alias spacing: column.spacing

    property int sideMargin: Geometry.leafMargin(width)
    readonly property real minimumWidth: Geometry.leafMinimum(column.Layout.minimumWidth)
    readonly property real naturalWidth: column.implicitWidth

    readonly property Item focused: Window.activeFocusItem

    function revealFocus() {
        if (!focused || !Geometry.isInside(focused, column))
            return
        const place = Geometry.focusRectangle(focused, column)
        area.showFocused(column.y + place.y - area.room, place.height + 2 * area.room)
    }

    // Again when everything has its place, which can be after it got the focus.
    onFocusedChanged: revealFocus()
    onHeightChanged: Qt.callLater(revealFocus)
    onWidthChanged: Qt.callLater(revealFocus)

    Connections {
        target: leaf.focused
        ignoreUnknownSignals: true
        function onRevealRectangleChanged() { Qt.callLater(leaf.revealFocus) }
    }

    ScrollArea {
        id: area

        anchors { fill: parent; margins: room }
        vertical: true
        contentLength: Math.max(height, column.implicitHeight + 2 * (leaf.margin - room))

        ColumnLayout {
            id: column

            readonly property int available: leaf.width - 2 * leaf.sideMargin

            // In the middle, on a whole pixel.
            x: Math.round((parent.width - width) / 2)
            y: Geometry.columnTop(leaf.height, implicitHeight, leaf.margin, leaf.centered) - area.room
            width: leaf.widest > 0 ? Math.min(leaf.widest, available) : available
            spacing: 0
            onHeightChanged: Qt.callLater(leaf.revealFocus)
        }
    }
}
