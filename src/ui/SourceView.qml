// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T

import "Geometry.js" as Geometry

// The lines of the source, with the pointed element highlighted. The model has
// the roles nodeId, indent, spans, foldId, folded and changed, and the methods
// toggleFold(foldId), firstRow(nodeId) and lastRow(nodeId).
//
// With the keyboard: Up, Down, Home and End move from line to line and point at
// it, Enter and Space open or close a fold.
FocusScope {
    id: view

    property alias model: list.model
    // The element that is pointed at, or 0.
    property alias pointedNode: matchedRows.nodeId

    signal pointed(int nodeId)

    // The visible part of the highlight in this item's coordinates. Empty when it
    // can't be seen.
    readonly property rect matchBox: {
        if (rowsInMatch === 0)
            return Qt.rect(0, 0, 0, 0)
        const x = Theme.panePadding - (matchedRows.indent === 0 ? 10 : 0)
        // Rows exist from a bit above to a bit below what is shown. An end without
        // a row is outside of that, and the box then ends just outside.
        const top = firstRow ? firstRow.y + firstRow.topEdge - list.contentY : -1
        const bottom = lastRow ? lastRow.y + lastRow.bottomEdge - list.contentY : list.height + 1
        return Geometry.visiblePart(Qt.rect(x, top, list.width - Theme.panePadding - x,
                                            bottom - top),
                                    list.width, list.height)
    }

    // The rows where the highlight starts and ends, while they exist, and how many
    // of its rows exist. The rows say so themselves, because only they know when
    // their place has changed.
    property SourceRow firstRow: null
    property SourceRow lastRow: null
    property int rowsInMatch: 0

    // Scrolls as little as needed to show where the pointed element starts.
    function revealMatch() {
        if (matchedRows.first >= 0)
            list.positionViewAtIndex(matchedRows.first, ListView.Contain)
    }

    MatchedRows {
        id: matchedRows

        model: list.model
    }

    ListView {
        id: list

        function goTo(row: int) {
            currentIndex = Math.max(0, Math.min(count - 1, row))
            const item = currentItem as SourceRow
            if (item)
                view.pointed(item.nodeId)
        }
        function toggleCurrentFold() {
            const item = currentItem as SourceRow
            if (item && item.foldId !== 0)
                model.toggleFold(item.foldId)
        }

        anchors.fill: parent
        focus: true
        activeFocusOnTab: true
        clip: true
        topMargin: 14
        bottomMargin: 16
        pixelAligned: true
        boundsBehavior: Flickable.StopAtBounds
        highlightMoveDuration: 0

        Accessible.role: Accessible.List
        Accessible.name: qsTr("Source")

        Keys.onUpPressed: goTo(currentIndex - 1)
        Keys.onDownPressed: goTo(currentIndex + 1)
        Keys.onReturnPressed: toggleCurrentFold()
        Keys.onEnterPressed: toggleCurrentFold()
        Keys.onSpacePressed: toggleCurrentFold()
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Home)
                goTo(0)
            else if (event.key === Qt.Key_End)
                goTo(count - 1)
            else
                return
            event.accepted = true
        }

        delegate: SourceRow {
            id: row

            width: ListView.view.width
            matched: matchedRows
            current: ListView.isCurrentItem && ListView.view.activeFocus
            onPointed: (nodeId) => view.pointed(nodeId)
            onFoldToggled: (foldId) => list.model.toggleFold(foldId)
            onStartsMatchChanged: {
                if (startsMatch)
                    view.firstRow = row
                else if (view.firstRow === row)
                    view.firstRow = null
            }
            onEndsMatchChanged: {
                if (endsMatch)
                    view.lastRow = row
                else if (view.lastRow === row)
                    view.lastRow = null
            }
            onInMatchChanged: view.rowsInMatch += inMatch ? 1 : -1
            Component.onDestruction: if (inMatch)
                --view.rowsInMatch
        }

        T.ScrollBar.vertical: ThinScrollBar {}
    }
}
