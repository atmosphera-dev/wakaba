// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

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

    // Its sizes. The lines are laid out before there are rows, so both have to agree.
    required property SourceMeasure sizes
    // The rows of the element that is pointed at.
    required property MatchedRows matched
    // A row that is kept for later shows nothing and belongs to nothing.
    property bool inUse: true
    // Whether the keyboard is on this line.
    property bool current: false

    signal pointed(int nodeId, point scenePosition)
    // Clicked, and not on a fold.
    signal chosen(int nodeId)
    signal foldToggled(int foldId)

    // A row that is being removed has no index.
    readonly property bool exists: inUse && index >= 0
    readonly property bool startsMatch: exists && index === matched.first
    readonly property bool endsMatch: exists && index === matched.last
    readonly property bool inMatch: exists && matched.first >= 0
                                    && index >= matched.first && index <= matched.last
    readonly property bool foldOnly: SourceMarkup.isFoldOnly(spans)

    // Where the text ends. When it takes several lines, they count as full.
    readonly property real textEnd: foldOnly ? fold.x + fold.width
                                  : code.lineCount > 1 ? code.x + code.width
                                                       : code.x + code.contentWidth

    // Lines are not whole pixels high, but their edges are drawn on whole ones.
    readonly property real topEdge: Math.round(y) - y
    readonly property real bottomEdge: Math.round(y + height) - y

    implicitHeight: foldOnly ? sizes.foldHeight
                             : code.lineCount * sizes.lineHeight + sizes.padding

    Accessible.role: Accessible.ListItem
    Accessible.name: SourceMarkup.plainText(spans)
    Accessible.description: changed ? qsTr("Changed") : ""

    HoverHandler {
        onHoveredChanged: if (hovered)
            row.pointed(row.nodeId, point.scenePosition)
    }
    TapHandler {
        enabled: !row.foldOnly
        onTapped: (point) => {
            const place = row.mapToItem(code, point.position)
            if (code.linkAt(place.x, place.y) === "")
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

    CodeText {
        id: code

        anchors {
            left: parent.left
            leftMargin: row.sizes.start + row.indent * row.sizes.indent
            right: parent.right
            rightMargin: row.sizes.end
            top: parent.top
            topMargin: row.sizes.padding / 2
        }
        visible: !row.foldOnly
        text: row.foldOnly ? "" : SourceMarkup.lineMarkup(row.spans, {
            tag: row.inMatch ? Theme.matchTag : Theme.tag,
            attribute: row.inMatch ? Theme.matchAttribute : Theme.attribute
        })
        textFormat: Text.StyledText
        color: row.inMatch ? Theme.matchInk : Theme.sourceInk
        linkColor: Theme.foldInk
        wrapMode: Text.Wrap
        Accessible.ignored: true
        onLinkActivated: row.foldToggled(row.foldId)
    }

    FlatButton {
        id: fold

        anchors {
            left: code.left
            verticalCenter: parent.verticalCenter
        }
        visible: row.foldOnly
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
        visible: row.current
    }
}
