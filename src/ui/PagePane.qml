// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

import "Geometry.js" as Geometry

// The left side of the book: whatever shows the page, with an outline around the
// element that is pointed at.
Item {
    id: pane

    // The page goes here and fills the space under the label.
    default property alias page: area.data
    property alias headingActions: actions.data
    property bool pageOnly: false
    property bool thinBar: false
    // The element's box in the coordinates of the page. Empty when there is none.
    property rect pointedBox
    // Whether the outline is shown at all.
    property bool pointing: true
    // A dark page gets a light outline.
    property bool darkPage: false
    // See PaneLabel.
    property alias titleRoom: label.titleRoom

    readonly property color outlineColor: darkPage ? Theme.outlineOnDark : Theme.outline
    // The visible part of the outline in this item's coordinates.
    readonly property rect outlineBox: {
        const part = Geometry.visiblePart(Qt.rect(outline.x, outline.y,
                                                  outline.width, outline.height),
                                          area.width, area.height)
        return part.width > 0 ? Qt.rect(area.x + part.x, area.y + part.y, part.width, part.height)
                              : part
    }

    Rectangle {
        id: heading

        readonly property bool stacked: actions.height > 0 && width < actions.implicitWidth
                                        + Math.max(100, pane.titleRoom) + 3 * Theme.panePadding
        anchors { left: parent.left; right: parent.right; top: parent.top }
        color: Theme.pageLabel
        visible: !pane.pageOnly
        height: pane.pageOnly ? 0 : label.height + (stacked ? actions.height : 0)
    }
    PaneLabel {
        id: label
        visible: !pane.pageOnly
        collapsible: pane.thinBar && actions.height === 0
        lineColor: Theme.spinePage

        anchors { left: parent.left; right: parent.right; top: parent.top }
        color: Theme.pageLabel
        glyph: "book"
        title: qsTr("Page")
    }
    Column {
        id: actions
        visible: !pane.pageOnly

        width: Math.max(0, pane.width - 2 * Theme.panePadding)
        anchors { right: heading.right; rightMargin: Theme.panePadding
                  top: heading.stacked ? label.bottom : heading.top }
    }
    Item {
        id: area

        anchors { left: parent.left; right: parent.right; top: heading.bottom; bottom: parent.bottom }
        clip: true
    }
    Item {
        anchors.fill: area
        clip: true

        Rectangle {
            id: outline

            readonly property rect place: Geometry.outlineAround(
                                              pane.pointedBox,
                                              Theme.outlineGap + Theme.outlineWidth)

            x: place.x
            y: place.y
            width: place.width
            height: place.height
            visible: pane.pointing && width > 0
            color: "transparent"
            border.width: Theme.outlineWidth
            border.color: pane.outlineColor
        }
    }
}
