// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry

// The open book: the page on one side, its source on the other, and a line from
// the pointed element to its code. The fold between them can be moved.
Item {
    id: book

    // The page goes here; see PagePane.
    default property alias page: pagePane.page
    property alias pointedBox: pagePane.pointedBox
    property alias darkPage: pagePane.darkPage
    property alias sourceModel: sourcePane.sourceModel
    property alias stylesModel: sourcePane.stylesModel
    property alias pointedNode: sourcePane.pointedNode
    property alias hasPage: sourcePane.hasPage
    property alias ownPage: sourcePane.ownPage
    // While a color is being mixed, keep pointing at the same element.
    readonly property alias mixing: sourcePane.mixing
    // The page's share of the width. Changes when the fold is moved.
    property real ratio: 0.51

    signal pointed(int nodeId)
    signal closeSourceRequested()

    function revealMatch() {
        sourcePane.revealMatch()
    }

    readonly property real available: width - spine.implicitWidth
    readonly property real pageWidth: Geometry.pageWidth(available, ratio, Theme.paneMinimum)

    function setPageWidth(wanted: real) {
        ratio = Geometry.pageWidth(available, wanted / available, Theme.paneMinimum) / available
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        PagePane {
            id: pagePane

            Layout.preferredWidth: book.pageWidth
            Layout.fillHeight: true
        }
        Spine {
            id: spine

            Layout.fillHeight: true
            onDragged: (x) => book.setPageWidth(x)
            onNudged: (distance) => book.setPageWidth(book.pageWidth + distance)
        }
        SourcePane {
            id: sourcePane

            Layout.fillWidth: true
            Layout.fillHeight: true
            onPointed: (nodeId) => book.pointed(nodeId)
            onCloseRequested: book.closeSourceRequested()
        }
    }

    JoiningLine {
        id: joiningLine

        readonly property rect from: pagePane.outlineBox
        readonly property rect to: sourcePane.matchBox

        objectName: "joiningLine"
        anchors.fill: parent
        visible: from.width > 0 && to.width > 0
        // Both ends sit in the middle of a two pixel border.
        start: Qt.point(pagePane.x + from.x + from.width - 1,
                        pagePane.y + from.y + from.height / 2)
        end: Qt.point(sourcePane.x + to.x + 1, sourcePane.y + to.y + to.height / 2)
        rimColor: book.darkPage ? Theme.outlineOnDark : "transparent"
        startColor: pagePane.outlineColor
    }
}
