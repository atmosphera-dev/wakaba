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
// it, Enter and Space open or close a fold, or choose a line without one.
FocusScope {
    id: view

    property alias model: list.model
    // The element that is pointed at, or 0.
    property alias pointedNode: matchedRows.nodeId

    signal pointed(int nodeId)
    // The element of this line was clicked.
    signal chosen(int nodeId)
    // Whoever looks at the source moved the mouse over it, scrolled it or used a key.
    signal touched()
    // The mouse is about to point at something else. Sent before anything else, so that
    // held can change in time.
    signal moving(point scenePosition)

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

    // Shows the pointed element: one line with as little scrolling as possible, more
    // lines so that they can be read.
    function revealMatch() {
        const first = matchedRows.first
        const last = matchedRows.last
        if (first < 0)
            return
        if (first === last) {
            list.positionViewAtIndex(first, ListView.Contain)
            return
        }
        let offset = list.contentY
        if (!list.itemAtIndex(first)) {
            offset = -Infinity
            list.positionViewAtIndex(first, ListView.Beginning)
        }
        // Only rows near the view exist. The end may turn up on the way there.
        for (let i = 0; i < 2; ++i) {
            const start = list.itemAtIndex(first)
            const end = list.itemAtIndex(last)
            if (!start)
                return
            list.contentY = Geometry.scrolledToRead(offset, list.height, start.y,
                                                    end ? end.y + end.height - start.y : Infinity,
                                                    list.originY - list.topMargin,
                                                    list.originY + list.contentHeight
                                                    + list.bottomMargin)
            list.forceLayout()
            offset = list.contentY
        }
    }

    // Shows the pointed element like revealMatch(), and it stays the pointed one until the
    // mouse comes here and leaves again. The keyboard goes on from its line.
    function showMatch() {
        const first = matchedRows.first
        if (first < 0)
            return
        kept = true
        led = true
        list.currentIndex = first
        revealMatch()
    }

    // Puts an element in the middle, or the place in it that is this part of its
    // lines, from 0 to 1. The mouse doesn't point at what passes under it then.
    function follow(nodeId: int, part: real) {
        const first = model?.firstRow(nodeId) ?? -1
        if (first < 0)
            return
        const last = model.lastRow(nodeId)
        const place = Geometry.rowAt(first, last, part)
        led = true
        list.positionViewAtIndex(place.row, ListView.Center)
        const item = list.itemAtIndex(place.row)
        if (item)
            list.contentY = Geometry.centered(item.y + place.part * item.height, list.height,
                                              list.originY - list.topMargin,
                                              list.originY + list.contentHeight
                                              + list.bottomMargin)
    }

    // Which line is at the top: how far it is below the first line of its element, and how
    // much of it is above the view. Another model can be shown meanwhile, and lines of this
    // one can come and go. Nothing when it is the beginning.
    function place(): var {
        const item = list.itemAt(0, list.contentY) as SourceRow
        if (!item)
            return undefined
        return {
            nodeId: item.nodeId,
            below: item.index - model.firstRow(item.nodeId),
            hidden: list.contentY - item.y
        }
    }
    // Goes back there. The mouse doesn't point at what passes under it then.
    function goToPlace(place: var) {
        led = true
        kept = false
        const first = place ? model?.firstRow(place.nodeId) ?? -1 : -1
        if (first < 0) {
            list.positionViewAtBeginning()
            // With the room above the first line.
            list.contentY = list.originY - list.topMargin
            return
        }
        const row = Math.min(first + place.below, list.count - 1)
        list.positionViewAtIndex(row, ListView.Beginning)
        const item = list.itemAtIndex(row)
        if (item)
            list.contentY = Math.min(item.y + place.hidden,
                                     Math.max(list.originY - list.topMargin,
                                              list.originY + list.contentHeight
                                              + list.bottomMargin - list.height))
    }

    // While the mouse only passes over the lines on its way somewhere else, it points at
    // nothing here.
    property bool held: false
    // A line was clicked: its element stays until release().
    property bool kept: false

    function release() {
        kept = false
    }

    // Whether the lines last moved by themselves, and not because of the user.
    property bool led: false
    // The element under the mouse, or 0.
    property int hoveredNode: 0

    function hover(nodeId: int, scenePosition: point) {
        moving(scenePosition)
        hoveredNode = nodeId
        pointAtHovered()
    }
    function pointAtHovered() {
        if (!led && !held && !kept && mouse.hovered && hoveredNode !== 0)
            pointed(hoveredNode)
    }
    function touch() {
        touched()
        if (!led)
            return
        led = false
        pointAtHovered()
    }
    function choose(nodeId: int) {
        kept = true
        chosen(nodeId)
    }

    onHeldChanged: pointAtHovered()

    HoverHandler {
        id: mouse

        property point last: Qt.point(-1, -1)

        // The line under a mouse that comes in may hear of it first.
        onHoveredChanged: view.pointAtHovered()
        // Also told when the lines move under a mouse that stands still.
        onPointChanged: {
            const now = point.scenePosition
            if (!hovered || (now.x === last.x && now.y === last.y))
                return
            last = now
            view.moving(now)
            view.touch()
        }
    }
    WheelHandler {
        // Only listens; the list scrolls by itself.
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        target: null
        blocking: false
        onWheel: view.touch()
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
            view.touch()
            if (item)
                view.pointed(item.nodeId)
        }
        function useCurrent() {
            const item = currentItem as SourceRow
            view.touch()
            if (item && item.foldId !== 0)
                model.toggleFold(item.foldId)
            else if (item)
                view.chosen(item.nodeId)
        }

        // When the CSS part takes room away, the pointed element must not end up behind it.
        // The mouse doesn't point at what moves under it then.
        property real room: 0

        onHeightChanged: {
            const before = room
            room = height
            const start = view.firstRow
            if (height >= before || !start || start.y < contentY
                || start.y >= contentY + before)
                return
            if (!mouse.hovered) {
                view.led = true
                view.revealMatch()
            } else if (start.y + start.height > contentY + height) {
                // Whoever points at a line here wants it to stay where it is, if possible.
                view.led = true
                positionViewAtIndex(start.index, ListView.Contain)
            }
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
        // The source jumps along with the page. New rows each time would take too long.
        reuseItems: true
        // Qt prepares rows outside the view in pauses between pictures. When another page is
        // shown during one, the window sometimes goes on drawing without end.
        cacheBuffer: 0

        Accessible.role: Accessible.List
        Accessible.name: qsTr("Source")

        Keys.onUpPressed: goTo(currentIndex - 1)
        Keys.onDownPressed: goTo(currentIndex + 1)
        Keys.onReturnPressed: useCurrent()
        Keys.onEnterPressed: useCurrent()
        Keys.onSpacePressed: useCurrent()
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
            ListView.onPooled: inUse = false
            ListView.onReused: inUse = true
            current: ListView.isCurrentItem && ListView.view.activeFocus
            onPointed: (nodeId, scenePosition) => view.hover(nodeId, scenePosition)
            onChosen: (nodeId) => view.choose(nodeId)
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

        T.ScrollBar.vertical: ThinScrollBar {
            onPressedChanged: if (pressed)
                view.touch()
        }
    }
}
