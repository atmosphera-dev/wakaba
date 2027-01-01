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
    // Page actions stay below the viewport, aligned with the content.
    property alias actions: footer.data
    // The widest it gets; it is then in the middle of the leaf. 0 for no limit.
    property int widest: 0
    property int margin: Theme.leafMargin
    property bool centered: false
    property alias spacing: column.spacing

    property int sideMargin: Geometry.leafMargin(width)
    readonly property real minimumWidth: Geometry.leafMinimum(column.Layout.minimumWidth)
    readonly property real naturalWidth: column.implicitWidth
    implicitHeight: column.implicitHeight + 2 * margin

    // Where the kid goes on, also when they have scrolled away from it.
    function showFocus() {
        area.showFocus()
    }

    ScrollArea {
        id: area

        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            bottom: footer.visible ? footer.top : parent.bottom
            margins: room
            bottomMargin: footer.visible ? 16 : room
        }
        vertical: true
        focusMargin: room
        contentLength: Math.max(height, column.implicitHeight + 2 * (leaf.margin - room))

        ColumnLayout {
            id: column

            readonly property int available: leaf.width - 2 * leaf.sideMargin

            // In the middle, on a whole pixel.
            x: Math.round((parent.width - width) / 2)
            y: Geometry.columnTop(leaf.height, implicitHeight, leaf.margin, leaf.centered) - area.room
            width: leaf.widest > 0 ? Math.min(leaf.widest, available) : available
            spacing: 0
        }
    }
    Row {
        id: footer

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        width: column.width
        spacing: 14
        visible: implicitHeight > 0
    }
}
