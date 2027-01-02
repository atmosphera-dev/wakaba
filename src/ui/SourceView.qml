// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T

import "Geometry.js" as Geometry

// The lines of the source, with the pointed element highlighted. The model has
// the roles nodeId, indent, spans, foldId, folded and changed, and the methods
// toggleFold(foldId), firstRow(nodeId) and lastRow(nodeId). What it needs for
// typing is in SourceEditor.
//
// A click on a piece that can be edited puts the cursor there. With the keyboard:
// Up, Down, Home and End move from line to line and point at it, Tab goes through
// the pieces of the pointed element, and Enter and Space start to edit a piece,
// open or close a fold, or choose a line that has neither.
FocusScope {
    id: view

    property var model: null
    // The element that is pointed at, or 0.
    property alias pointedNode: matchedRows.nodeId

    signal pointed(int nodeId, bool byMouse)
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
        if (matchedRows.first < 0 || matchedRows.last >= lines.count)
            return Qt.rect(0, 0, 0, 0)
        const x = Theme.panePadding - (matchedRows.indent === 0 ? 10 : 0)
        // The places of the rows change with these.
        const moves = [lines.start, lines.end]
        const above = list.contentY - scrolling.shift
        // Edges are drawn on whole pixels; see SourceRow.
        const top = Math.round(lines.rowTop(matchedRows.first)) - above
        const bottom = Math.round(lines.rowTop(matchedRows.last + 1)) - above
        return moves && Geometry.visiblePart(Qt.rect(x, top, list.width - Theme.panePadding - x,
                                                     bottom - top),
                                             list.width, list.height)
    }

    // Where the text of the first highlighted row ends in this item's coordinates, as far
    // right as possible when that row isn't there.
    readonly property real matchTextEnd: firstRow && firstRow.y >= list.contentY ? firstRow.textEnd
                                                                                 : width

    // The row where the highlight starts, while there is an item for it. It says so itself.
    property SourceRow firstRow: null

    // Shows the pointed element: one line with as little scrolling as possible, more
    // lines so that they can be read.
    function revealMatch() {
        const first = matchedRows.first
        if (first < 0)
            return
        lines.settle()
        if (first === matchedRows.last)
            list.show(first)
        else
            list.scrollTo(Geometry.scrolledToRead(
                list.contentY, list.height, lines.rowTop(first),
                lines.rowTop(matchedRows.last + 1) - lines.rowTop(first),
                list.beginning, list.beginning + list.length))
    }

    // Shows the pointed element like revealMatch(), and it stays the pointed one until the
    // mouse comes here and leaves again. The keyboard goes on from its line.
    function showMatch() {
        const first = matchedRows.first
        if (first < 0)
            return
        kept = true
        passing = true
        lines.currentRow = first
        revealMatch()
    }

    // Puts an element in the middle, or the place in it that is this part of its
    // lines, from 0 to 1. The mouse doesn't point at what passes under it then.
    function follow(nodeId: int, part: real) {
        const first = model?.firstRow(nodeId) ?? -1
        if (first < 0)
            return
        const place = Geometry.rowAt(first, model.lastRow(nodeId), part)
        lines.settle()
        passing = true
        list.scrollTo(Geometry.centered(lines.rowTop(place.row)
                                        + place.part * lines.rowHeight(place.row),
                                        list.height, list.beginning, list.beginning + list.length))
    }

    // The new bounds are known, but Flickable hasn't yet moved the last line
    // back into bounds. Account for the heading here so it doesn't move twice.
    signal viewportResized()

    function keepPosition(top: real) {
        const before = list.previousTop
        list.previousTop = top
        if (before >= 0 && top !== before)
            list.contentY = list.bounded(list.contentY + top - before)
    }

    // Which line is at the top: how far it is below the first line of its element, and how
    // much of it is above the view. Another model can be shown meanwhile, and lines of this
    // one can come and go. Nothing when it is the beginning.
    function place(): var {
        lines.settle()
        const row = lines.rowAt(list.contentY)
        if (row < 0)
            return undefined
        const nodeId = lines.value(row, "nodeId")
        return {
            nodeId: nodeId,
            below: row - model.firstRow(nodeId),
            hidden: list.contentY - lines.rowTop(row)
        }
    }
    // Goes back there. The mouse doesn't point at what passes under it then.
    function goToPlace(place: var) {
        passing = true
        kept = false
        lines.ensurePolished()
        lines.settle()
        const first = place ? model?.firstRow(place.nodeId) ?? -1 : -1
        if (first < 0) {
            list.scrollTo(list.beginning)
            return
        }
        const row = Math.max(first, Math.min(first + place.below,
                                             model.lastRow(place.nodeId), lines.count - 1))
        // A row can begin between pixels after wrapping at another width. Rounding here
        // would slowly lose the saved offset with each switch.
        list.contentY = list.bounded(lines.rowTop(row) + place.hidden)
    }

    // Somebody types into a piece. The element should stay the same meanwhile.
    readonly property alias editing: editor.active

    // Starts to type into a span of a line. With a place in its text the cursor goes there.
    function edit(row: int, span: int, place: var) {
        const piece = lines.value(row, "spans")[span]
        lines.currentRow = row
        list.currentSpan = span
        choose(lines.value(row, "nodeId"))
        if (!editor.begin(piece))
            return
        startedAt = Date.now()
        lines.settle()
        const item = lines.itemAt(row) as SourceRow
        if (item && place)
            editor.cursorPosition = item.letterAt(place)
    }
    // When a click started that. A second one right after it means the word.
    property real startedAt: 0

    // The keyboard comes to the lines, and they show it unless it was the mouse.
    function goOnWithKeyboard(reason: int) {
        list.forceActiveFocus(reason)
        list.quiet = reason !== Qt.TabFocusReason
    }
    // The keyboard comes to the lines without a sign of that, because the mouse did it.
    function takeKeyboard() {
        list.forceActiveFocus(Qt.MouseFocusReason)
        list.quiet = true
    }

    // While the mouse only passes over the lines on its way somewhere else, it points at
    // nothing here.
    property bool held: false
    // A line was clicked: its element stays until release().
    property bool kept: false

    function release() {
        kept = false
    }
    // The same for the element that is pointed at now.
    function keep() {
        kept = pointedNode !== 0
    }

    // Whether the lines moved since the mouse itself last did. What passes under a mouse
    // that stands still is not meant, and neither is anything while the lines still move.
    property bool passing: false
    readonly property bool scrolled: scrolling.moving || bar.pressed
    onScrolledChanged: if (scrolled)
        passing = true
    // The element under the mouse, or 0.
    property int hoveredNode: 0

    // The mouse is on a line of this element, because one of the two has moved.
    function hover(nodeId: int, scenePosition: point) {
        hoveredNode = nodeId
        if (mouse.follow(scenePosition))
            pointAtHovered()
        else
            passing = true
    }
    function pointAtHovered() {
        if (!passing && !scrolled && !held && !kept && !editing && mouse.hovered
            && hoveredNode !== 0)
            pointed(hoveredNode, true)
    }
    function choose(nodeId: int) {
        kept = true
        chosen(nodeId)
    }

    onHeldChanged: pointAtHovered()

    HoverHandler {
        id: mouse

        property point last: Qt.point(-1, -1)

        // Returns false when the mouse is still where it was.
        function follow(now: point): bool {
            if (now.x === last.x && now.y === last.y)
                return false
            last = now
            view.moving(now)
            view.touched()
            view.passing = view.scrolled
            return true
        }

        // The line under a mouse that comes in hears of it first.
        onHoveredChanged: view.pointAtHovered()
        // Also told when the lines move under a mouse that stands still.
        onPointChanged: {
            const passed = view.passing
            if (hovered && follow(point.scenePosition) && passed)
                view.pointAtHovered()
        }
    }

    MatchedRows {
        id: matchedRows

        model: view.model
    }

    Flickable {
        id: list

        objectName: "sourceLines"

        // The place where the first line is at the top, and how long everything is.
        readonly property real beginning: -topMargin
        readonly property real length: topMargin + contentHeight + bottomMargin

        function bounded(place: real): real {
            // The length may be that of a moment ago.
            lines.settle()
            return Math.max(beginning, Math.min(beginning + length - height, place))
        }
        function scrollTo(place: real) {
            contentY = Math.round(bounded(place))
        }
        // Scrolls as little as needed to show a row.
        function show(row: int) {
            scrollTo(Geometry.scrolledToShow(contentY, height, lines.rowTop(row),
                                             lines.rowHeight(row)))
        }
        // Whether the mouse brought the keyboard here. Then nothing marks its place.
        property bool quiet: false
        // The span of the current line that the keyboard is on, or -1.
        property int currentSpan: -1

        onActiveFocusChanged: quiet = false

        // What can be edited in the pointed element itself.
        function pieces(): var {
            const found = []
            for (let row = matchedRows.first; row >= 0 && row <= matchedRows.last; ++row) {
                if (lines.value(row, "nodeId") !== matchedRows.nodeId)
                    continue
                lines.value(row, "spans").forEach((span, i) => {
                    if (span.node !== undefined)
                        found.push({ row: row, span: i })
                })
            }
            return found
        }
        // The keyboard goes to the next piece, or the one before. False when there is none.
        function goToPiece(back: bool): bool {
            const all = pieces()
            const now = all.findIndex((piece) => piece.row === lines.currentRow
                                                 && piece.span === currentSpan)
            const next = now < 0 ? (back ? all.length - 1 : 0) : now + (back ? -1 : 1)
            quiet = false
            currentSpan = all[next]?.span ?? -1
            if (currentSpan < 0)
                return false
            lines.currentRow = all[next].row
            show(lines.currentRow)
            view.touched()
            return true
        }

        // The keyboard goes to a line and points at it.
        function goTo(row: int) {
            if (lines.count === 0)
                return
            quiet = false
            currentSpan = -1
            lines.currentRow = Math.max(0, Math.min(lines.count - 1, row))
            show(lines.currentRow)
            view.touched()
            view.pointed(lines.value(lines.currentRow, "nodeId"), false)
        }
        function useCurrent() {
            view.touched()
            quiet = false
            if (lines.currentRow < 0)
                return
            if (currentSpan >= 0) {
                view.edit(lines.currentRow, currentSpan, undefined)
                return
            }
            const foldId = lines.value(lines.currentRow, "foldId")
            if (foldId !== 0)
                view.model.toggleFold(foldId)
            else
                view.chosen(lines.value(lines.currentRow, "nodeId"))
        }

        // When the CSS part takes room away, the pointed element must not end up behind it.
        // The mouse doesn't point at what moves under it then.
        property real room: 0
        property real previousTop: -1

        onHeightChanged: {
            const before = room
            room = height
            const oldTop = previousTop
            view.viewportResized()
            if (oldTop !== previousTop)
                return
            const first = matchedRows.first
            const start = first < 0 ? 0 : lines.rowTop(first)
            if (height >= before || first < 0 || start < contentY || start >= contentY + before)
                return
            if (!mouse.hovered)
                view.revealMatch()
            // Whoever points at a line here wants it to stay where it is, if possible.
            else if (start + lines.rowHeight(first) > contentY + height)
                show(first)
        }
        onContentYChanged: view.passing = true

        anchors.fill: parent
        contentWidth: width
        // The first line is not always at 0; see RowView. Whole numbers, so that both ends
        // are on whole pixels.
        contentHeight: Math.ceil(lines.end)
        topMargin: 14 - Math.floor(lines.start)
        bottomMargin: 16
        focus: true
        activeFocusOnTab: true
        clip: true
        // Row tops can be fractional after wrapping. A saved place must keep that exact
        // offset; explicit scrolling still rounds in scrollTo().
        pixelAligned: false
        boundsBehavior: Flickable.StopAtBounds

        Accessible.role: Accessible.List
        Accessible.name: qsTr("Source")

        Keys.onUpPressed: goTo(lines.currentRow - 1)
        Keys.onDownPressed: goTo(lines.currentRow + 1)
        Keys.onReturnPressed: useCurrent()
        Keys.onEnterPressed: useCurrent()
        Keys.onSpacePressed: useCurrent()
        Keys.onTabPressed: (event) => event.accepted = goToPiece(false)
        Keys.onBacktabPressed: (event) => event.accepted = goToPiece(true)
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Home)
                goTo(0)
            else if (event.key === Qt.Key_End)
                goTo(lines.count - 1)
            else
                return
            event.accepted = true
        }

        T.ScrollBar.vertical: ThinScrollBar {
            id: bar

            onPressedChanged: if (pressed)
                view.touched()
        }

        RowView {
            id: lines

            width: list.width
            model: view.model
            viewY: list.contentY
            viewHeight: list.height
            keptRow: view.editing ? currentRow : matchedRows.first
            onRestarted: {
                list.currentSpan = -1
                list.contentY = list.beginning
            }
            measure: SourceMeasure {
                id: sourceSizes

                font: Theme.codeFont
                lineHeight: Theme.codeLine
                padding: 4
                start: Theme.panePadding
                // Inside the border of the highlight, whether it shows or not, so that
                // pointing at a line never breaks it differently.
                end: Theme.panePadding + 4
                indent: Theme.sourceIndent
                indentShare: Theme.indentShare
                foldHeight: Theme.control + 14
                remarkFont: Theme.problemFont
                remarkLine: 20
                remarkEnd: Theme.panePadding + 10
                remarkPadding: 10
                remarkAbove: 8
                remarkBelow: 8
            }
            delegate: SourceRow {
                id: row

                sizes: sourceSizes
                matched: matchedRows
                current: index === lines.currentRow && list.activeFocus && !list.quiet
                currentSpan: list.currentSpan
                editor: editor
                onPointed: (nodeId, scenePosition) => view.hover(nodeId, scenePosition)
                onChosen: (nodeId) => {
                    view.takeKeyboard()
                    view.choose(nodeId)
                }
                onPieceTapped: (span, place) => view.edit(index, span, place)
                onPressedAgain: {
                    const pause = Date.now() - view.startedAt
                    if (pause < Application.styleHints.mouseDoubleClickInterval)
                        row.selectWord()
                }
                onFoldToggled: (foldId) => view.model.toggleFold(foldId)
                onPutBackWanted: view.model.putBack(index)
                onStartsMatchChanged: {
                    if (startsMatch)
                        view.firstRow = row
                    else if (view.firstRow === row)
                        view.firstRow = null
                }
            }
        }
    }
    // Where the cursor is drawn. An input method shows its words there.
    Item {
        id: writing

        readonly property SourceRow row: editor.active
                                         ? lines.itemAt(lines.currentRow) as SourceRow : null
        readonly property rect cursorPlace: {
            // The place of the row changes with these.
            const moves = [list.contentY, lines.start]
            return row && moves ? row.mapToItem(view, row.cursorBox) : Qt.rect(0, 0, 0, 0)
        }

        // The line that is typed into can get longer than what is shown.
        function reveal() {
            if (row)
                list.scrollTo(Geometry.scrolledToShow(list.contentY, list.height,
                                                      row.y + row.cursorBox.y,
                                                      row.cursorBox.height))
        }

        x: cursorPlace.x - editor.cursorRectangle.x
        y: cursorPlace.y

        SourceEditor {
            id: editor

            model: view.model
            onPassed: (back) => {
                model.endEdit()
                list.forceActiveFocus(Qt.TabFocusReason)
                if (!list.goToPiece(back))
                    list.nextItemInFocusChain(!back)
                        .forceActiveFocus(back ? Qt.BacktabFocusReason : Qt.TabFocusReason)
            }
            onShownCursorChanged: Qt.callLater(writing.reveal)
            // Not to the page: the next letters may still be meant for here.
            onActiveChanged: if (!active && activeFocus)
                list.forceActiveFocus(Qt.OtherFocusReason)
        }
    }
    Scrolling {
        id: scrolling

        target: list
        onUsed: view.touched()
    }
}
