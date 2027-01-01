// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

import "SourceMarkup.js" as SourceMarkup

// One line of the source. A line that is only a fold is a button.
Item {
    id: row

    required property int index
    required property int nodeId
    required property int indent
    required property var spans
    required property int foldId
    required property bool changed
    // Something to say about a piece of this line, or nothing.
    required property string remark
    // Whether it says that the page has replaced what was typed.
    required property bool replaced

    // Its sizes. The lines are laid out before there are rows, so both have to agree.
    required property SourceMeasure sizes
    // The rows of the element that is pointed at.
    required property MatchedRows matched
    // A row that is kept for later shows nothing and belongs to nothing.
    property bool inUse: true
    // Whether the keyboard is on this line, and on which of its spans, or -1.
    property bool current: false
    property int currentSpan: -1
    // What types into a piece of the source, perhaps into one of this line.
    required property SourceEditor editor

    signal pointed(int nodeId, point scenePosition)
    // Clicked at this place of the text, on a span that can be edited.
    signal pieceTapped(int span, point place)
    // The same while the editor is in this line, after it has put its cursor there.
    signal pressedAgain()
    // Clicked, and not on a fold.
    signal chosen(int nodeId)
    signal foldToggled(int foldId)
    // The words that the page has replaced should come back.
    signal putBackWanted()

    // A row that is being removed has no index.
    readonly property bool exists: inUse && index >= 0
    readonly property bool startsMatch: exists && index === matched.first
    readonly property bool endsMatch: exists && index === matched.last
    readonly property bool inMatch: exists && matched.first >= 0
                                    && index >= matched.first && index <= matched.last
    readonly property bool foldOnly: SourceMarkup.isFoldOnly(spans)

    // The span that somebody types into, or -1.
    readonly property int editedSpan: exists && editor.active
                                      ? spans.findIndex((span) => editor.isAt(span)) : -1
    // Whether this line says something about the pointed element itself, and not about what is
    // in it.
    readonly property bool ofPointed: inMatch && nodeId === matched.nodeId

    // The lines under what can be edited, each with its box.
    function editableBoxes(): list<rect> {
        const boxes = []
        spans.forEach((span, i) => {
            if (span.node !== undefined && i !== editedSpan)
                boxes.push(...places.boxes(i))
        })
        // Somebody has to find those without a letter, too.
        return boxes.map((box) => box.width > 0 ? box : Qt.rect(box.x - 4, box.y, 8, box.height))
    }
    // Inline folds have the same fill as a whole-line fold.
    function foldBoxes(): list<rect> {
        const boxes = []
        spans.forEach((span, i) => {
            if (span.kind === "fold")
                boxes.push(...places.boxes(i))
        })
        return boxes
    }
    // The boxes around what is typed into, and around what the page can't use.
    function fields(): var {
        const fields = []
        spans.forEach((span, i) => {
            const wrong = span.wrong ?? false
            if (i === editedSpan || wrong)
                places.boxes(i).forEach((box) => fields.push({ box: box, wrong: wrong }))
        })
        return fields
    }
    // Where the cursor of the editor is, while it is in this line.
    readonly property rect cursorBox: Qt.rect(cursor.x, cursor.y, cursor.width, cursor.height)
    // Selects the word that the cursor is in.
    function selectWord() {
        const word = places.wordAt(editedSpan, editor.cursorPosition)
        editor.select(word.x, word.y)
    }
    // The letter of the edited span at this place of the text.
    function letterAt(place: point): int {
        return places.letterAt(editedSpan, place)
    }

    // Where the text ends. When it takes several lines, they count as full.
    readonly property real textEnd: foldOnly ? fold.x + fold.width
                                  : code.lineCount > 1 ? code.x + code.width
                                                       : code.x + code.contentWidth

    // Lines are not whole pixels high, but their edges are drawn on whole ones.
    readonly property real topEdge: Math.round(y) - y
    readonly property real bottomEdge: Math.round(y + height) - y

    implicitHeight: foldOnly ? sizes.foldHeight
                             : code.lineCount * sizes.lineHeight + sizes.padding
                               + (note.visible ? sizes.remarkAbove + note.height + sizes.remarkBelow
                                               : 0)

    Accessible.role: Accessible.ListItem
    Accessible.name: SourceMarkup.plainText(spans)
    Accessible.description: changed ? qsTr("Changed") : ""

    SourcePlaces {
        id: places

        spans: row.spans
        font: code.font
        width: code.width
        lineHeight: row.sizes.lineHeight
    }

    HoverHandler {
        id: mouse

        readonly property bool overPiece: hovered && !row.foldOnly
            && places.pieceAt(row.mapToItem(code, point.position)) >= 0

        cursorShape: code.hoveredLink ? Qt.PointingHandCursor : overPiece ? Qt.IBeamCursor : Qt.ArrowCursor
        onHoveredChanged: if (hovered)
            row.pointed(row.nodeId, point.scenePosition)
    }
    TapHandler {
        enabled: !row.foldOnly
        onTapped: (point) => {
            const place = row.mapToItem(code, point.position)
            if (code.linkAt(place.x, place.y) !== "")
                return
            const piece = places.pieceAt(place)
            if (piece >= 0)
                row.pieceTapped(piece, place)
            else
                row.chosen(row.nodeId)
        }
    }

    // Every row draws its part of the highlight: one box that reaches past the
    // row where the element goes on, cut off at the row's edges.
    Item {
        id: highlight

        // Text at the very left still gets some room inside the box.
        x: Theme.panePadding - (row.matched.indent === 0 ? 10 : 0)
        y: row.topEdge
        width: row.width - Theme.panePadding - x
        height: row.bottomEdge - row.topEdge
        visible: row.inMatch
        clip: true

        Rectangle {
            anchors {
                fill: parent
                topMargin: row.startsMatch ? 0 : -2 * radius
                bottomMargin: row.endsMatch ? 0 : -2 * radius
            }
            radius: Theme.matchRadius
            color: Theme.match
            border.width: 2
            border.color: Theme.outline
        }
    }

    Repeater {
        model: places.version >= 0 ? row.fields() : []

        Rectangle {
            required property var modelData
            readonly property rect box: modelData.box

            objectName: "editField"
            x: Math.round(code.x + box.x) - 3
            y: Math.round(code.y + box.y)
            width: Math.round(box.width) + 6
            height: Math.round(box.height)
            radius: 3
            color: Theme.editField
            border.width: 2
            border.color: modelData.wrong ? Theme.danger : Theme.focus
        }
    }
    // What of the edited piece is selected.
    Repeater {
        model: row.editedSpan >= 0 && row.editor.selectionStart < row.editor.selectionEnd
               && places.version >= 0
               ? places.boxesOf(row.editedSpan, row.editor.selectionStart, row.editor.selectionEnd)
               : []

        Rectangle {
            required property rect modelData

            x: code.x + modelData.x
            y: Math.round(code.y + modelData.y) + 3
            width: modelData.width
            height: Math.round(modelData.height) - 6
            color: Theme.editSelection
        }
    }

    Repeater {
        model: !row.foldOnly && row.foldId && places.version >= 0 ? row.foldBoxes() : []

        Rectangle {
            required property rect modelData

            objectName: "inlineFold"
            x: code.x + modelData.x
            y: code.y + modelData.y
            width: modelData.width
            height: modelData.height
            radius: 4
            color: Theme.fold
        }
    }

    CodeText {
        id: code

        anchors {
            left: parent.left
            leftMargin: row.sizes.start + row.sizes.indentAt(row.indent, row.width)
            right: parent.right
            rightMargin: row.sizes.end
            top: parent.top
            topMargin: row.sizes.padding / 2
        }
        visible: !row.foldOnly
        text: row.foldOnly ? "" : SourceMarkup.lineMarkup(row.spans, {
            tag: row.inMatch ? Theme.matchTag : Theme.tag,
            attribute: row.inMatch ? Theme.matchAttribute : Theme.attribute,
            wrong: Theme.danger
        })
        textFormat: Text.StyledText
        color: row.inMatch ? Theme.matchInk : Theme.sourceInk
        linkColor: Theme.foldInk
        wrapMode: Text.Wrap
        Accessible.ignored: true
        onLinkActivated: row.foldToggled(row.foldId)
    }

    Repeater {
        model: row.ofPointed && places.version >= 0 ? row.editableBoxes() : []

        Dots {
            required property rect modelData

            objectName: "editable"
            x: code.x + modelData.x
            y: Math.round(code.y + modelData.y + code.baselineOffset) + 3
            width: modelData.width
            color: code.color
        }
    }
    // Around the piece that the keyboard is on.
    Repeater {
        model: row.current && row.currentSpan >= 0 && row.editedSpan < 0 && places.version >= 0
               ? places.boxes(row.currentSpan) : []

        Rectangle {
            required property rect modelData

            x: Math.round(code.x + modelData.x) - 4
            y: Math.round(code.y + modelData.y)
            width: Math.round(modelData.width) + 8
            height: Math.round(modelData.height)
            radius: 3
            color: "transparent"
            border.width: 3
            border.color: Theme.focus
        }
    }
    Rectangle {
        id: cursor

        readonly property point place: row.editedSpan >= 0 && places.version >= 0
                                       ? places.cursor(row.editedSpan, row.editor.shownCursor)
                                       : Qt.point(0, 0)

        objectName: "sourceCursor"
        visible: row.editedSpan >= 0 && row.editor.cursorOn
        x: Math.round(code.x + place.x) - 1
        y: Math.round(code.y + place.y) + 3
        width: 2
        height: Math.round(row.sizes.lineHeight) - 6
        color: Theme.sourceInk
    }
    Rectangle {
        id: note

        objectName: "remark"
        anchors {
            left: code.left
            right: parent.right
            rightMargin: row.sizes.remarkEnd
            top: parent.top
            topMargin: row.sizes.padding + code.lineCount * row.sizes.lineHeight
                       + row.sizes.remarkAbove
        }
        height: row.sizes.remarkHeight(row.remark, row.replaced, row.indent, row.width)
        visible: row.remark !== ""
        radius: 6
        color: Theme.notice
        // Said only while somebody works here, not when the line comes into view.
        onVisibleChanged: if (visible && row.editedSpan >= 0)
            Accessible.announce(row.remark, Accessible.Assertive)
        Accessible.role: Accessible.AlertMessage
        Accessible.name: row.remark

        UiText {
            id: words

            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                margins: row.sizes.remarkPadding
            }
            text: row.remark
            font: row.sizes.remarkFont
            color: Theme.danger
            wrapMode: Text.Wrap
            lineHeight: row.sizes.remarkLine
            lineHeightMode: Text.FixedHeight
            Accessible.ignored: true
        }
        LinkButton {
            anchors { left: words.left; top: words.bottom }
            height: row.sizes.remarkLine
            verticalPadding: 0
            visible: row.replaced
            text: qsTr("Put my words back")
            onClicked: row.putBackWanted()
        }
    }
    // While somebody types here, the mouse moves the cursor and selects.
    MouseArea {
        function placeOf(mouse: MouseEvent): point {
            return mapToItem(code, mouse.x, mouse.y)
        }

        anchors.fill: parent
        enabled: row.editedSpan >= 0
        cursorShape: mouse.overPiece ? Qt.IBeamCursor : Qt.ArrowCursor
        preventStealing: true
        onPressed: (event) => {
            const place = placeOf(event)
            event.accepted = places.pieceAt(place) === row.editedSpan
            if (!event.accepted)
                return
            row.editor.cursorPosition = row.letterAt(place)
            row.pressedAgain()
        }
        onPositionChanged: (event) => row.editor.selectTo(row.letterAt(placeOf(event)))
        onDoubleClicked: row.selectWord()
    }

    FlatButton {
        id: fold

        anchors {
            left: code.left
            verticalCenter: parent.verticalCenter
        }
        visible: row.foldOnly
        // In a slim source the words end in an ellipsis, and not past the edge.
        width: Math.min(implicitWidth, row.width - code.anchors.leftMargin - row.sizes.end)
        text: row.foldOnly ? SourceMarkup.plainText(row.spans) : ""
        font: Theme.foldFont
        lineHeight: Theme.foldLine
        ink: Theme.foldInk
        fill: Theme.fold
        horizontalPadding: 12
        // The list of lines has the focus and says which line is current.
        focusPolicy: Qt.NoFocus
        activeFocusOnTab: false
        onClicked: row.foldToggled(row.foldId)
    }

    FocusRing {
        anchors.fill: row.foldOnly ? fold : highlight
        around: row.foldOnly ? Theme.controlRadius : Theme.matchRadius
        visible: row.current && row.currentSpan < 0
    }
}
