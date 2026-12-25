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

    readonly property real available: width - spine.implicitWidth
    readonly property real leftWidth: Geometry.pageWidth(available, ratio, Theme.paneMinimum)

    function setLeftWidth(wanted: real) {
        ratio = Geometry.pageWidth(available, wanted / available, Theme.paneMinimum) / available
    }

    RowLayout {
        anchors.fill: parent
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
