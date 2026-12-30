// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry

// The source where there is no room for it: the tags, and which of them belongs to the element
// that is pointed at.
Rectangle {
    id: tags

    property var sourceModel: null
    property int pointedNode: 0

    signal pointed(int nodeId)
    signal chosen(int nodeId)
    signal moving(point scenePosition)
    signal widenWanted()

    // The highlighted tag in this item's coordinates, as far as it can be seen.
    readonly property rect matchBox: {
        const item = list.matchedItem
        if (!item)
            return Qt.rect(0, 0, 0, 0)
        const part = Geometry.visiblePart(
                Qt.rect(item.x, item.y - list.contentY, item.width, item.height),
                list.width, list.height)
        return Geometry.placed(part, list)
    }

    function takeKeyboard(reason: int) {
        list.forceActiveFocus(reason)
    }

    color: Theme.source

    MatchedRows {
        id: matched

        model: tags.sourceModel
        nodeId: tags.pointedNode
    }

    Rectangle {
        id: heading

        width: parent.width
        height: Theme.paneLabel
        color: Theme.sourceLabel

        UiText {
            anchors.centerIn: parent
            text: qsTr("Source")
            font: Theme.sourceTagsFont
            color: Theme.labelInk
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
    }
    FlatButton {
        id: widen

        anchors { top: heading.bottom; topMargin: 10; horizontalCenter: parent.horizontalCenter }
        glyph: "back"
        text: qsTr("Widen")
        horizontalPadding: 5
        gap: 3
        ink: Theme.undo
        fill: "white"
        edge: Theme.stylesLine
        onClicked: tags.widenWanted()
    }
    ListView {
        id: list

        // The mouse is here, so nothing moves under it.
        readonly property bool hovered: mouse.hovered
        // Looked up again whenever tags come or go.
        readonly property int matchedRow: count > 0 && matched.first >= 0
                                          ? rows.fromSource(matched.first) : -1
        readonly property Item matchedItem: count > 0 && matchedRow >= 0
                                            ? itemAtIndex(matchedRow) : null

        function showMatch() {
            if (matchedRow >= 0 && !hovered)
                positionViewAtIndex(matchedRow, ListView.Contain)
        }

        anchors {
            left: parent.left
            right: parent.right
            top: widen.bottom
            bottom: parent.bottom
            margins: 6
            topMargin: 10
        }
        objectName: "sourceTags"
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        activeFocusOnTab: true
        reuseItems: false
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Source")
        onMatchedRowChanged: showMatch()
        onHeightChanged: showMatch()
        Keys.onReturnPressed: currentItem?.choose()
        Keys.onEnterPressed: currentItem?.choose()

        model: TagRows {
            id: rows

            sourceModel: tags.sourceModel
        }
        delegate: Rectangle {
            id: row

            required property int index
            required property int nodeId
            required property string tag

            readonly property bool isMatch: index === list.matchedRow

            function choose() {
                tags.chosen(nodeId)
            }

            width: list.width
            height: isMatch ? 42 : 36
            radius: Theme.matchRadius
            color: isMatch ? Theme.match : "transparent"
            border.width: isMatch ? 2 : 0
            border.color: Theme.outline
            Accessible.role: Accessible.ListItem
            Accessible.name: tag

            CodeText {
                anchors {
                    left: parent.left
                    right: parent.right
                    margins: 6
                    verticalCenter: parent.verticalCenter
                }
                topPadding: 0
                verticalAlignment: Text.AlignVCenter
                text: row.tag
                font: Theme.sourceTagFont
                color: Theme.tag
                elide: Text.ElideRight
                Accessible.ignored: true
            }
            FocusRing {
                visible: list.activeFocus && row.ListView.isCurrentItem
            }
            HoverHandler {
                onHoveredChanged: if (hovered)
                    tags.pointed(row.nodeId)
            }
            TapHandler {
                onTapped: row.choose()
            }
        }

        HoverHandler {
            id: mouse

            onPointChanged: tags.moving(point.scenePosition)
        }
    }
}
