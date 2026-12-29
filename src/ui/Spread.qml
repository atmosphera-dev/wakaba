// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry

// The open book with something of Wakaba's own on both sides. The fold between them
// can be moved, as in Book.
Item {
    id: spread

    // The two sides, each filling its parent.
    property alias leftLeaf: leftSlot.data
    property alias rightLeaf: rightSlot.data
    // The left side's share of the width. Changes when the fold is moved.
    property real ratio: 0.51
    property real minimumLeftWidth: Theme.paneMinimum
    property real minimumRightWidth: Theme.paneMinimum

    readonly property real available: row.width - spine.implicitWidth
    readonly property real leftWidth: Geometry.spreadWidth(available, ratio, minimumLeftWidth,
                                                         minimumRightWidth)
    readonly property Item focused: Window.activeFocusItem

    function setLeftWidth(wanted: real) {
        ratio = Geometry.spreadWidth(available, wanted / available, minimumLeftWidth,
                                     minimumRightWidth) / available
    }
    function revealFocus() {
        if (focused && Geometry.isInside(focused, row)) {
            const place = Geometry.focusRectangle(focused, row)
            area.showFocused(place.x, place.width)
        }
    }
    onFocusedChanged: Qt.callLater(revealFocus)
    onWidthChanged: Qt.callLater(revealFocus)

    Connections {
        target: spread.focused
        ignoreUnknownSignals: true
        function onRevealRectangleChanged() { Qt.callLater(spread.revealFocus) }
    }

    ScrollArea {
        id: area

        anchors.fill: parent
        contentLength: Math.max(width, spread.minimumLeftWidth + spread.minimumRightWidth
                                       + spine.implicitWidth)

        RowLayout {
            id: row

            width: area.contentLength
            height: area.height
            spacing: 0

            FocusScope {
                id: leftSlot

                Layout.preferredWidth: spread.leftWidth
                Layout.fillHeight: true
            }
            Spine {
                id: spine

                Layout.fillHeight: true
                Accessible.name: qsTr("Fold between the two sides")
                onDragged: (x) => spread.setLeftWidth(x)
                onNudged: (distance) => spread.setLeftWidth(spread.leftWidth + distance)
            }
            FocusScope {
                id: rightSlot

                Layout.fillWidth: true
                Layout.fillHeight: true
            }
        }
    }
}
