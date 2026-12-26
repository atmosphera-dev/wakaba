// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The right side of the book: the page's HTML, and under it the CSS of the
// element that is pointed at.
Rectangle {
    id: pane

    property alias sourceModel: lines.model
    property var stylesModel: null
    property alias pointedNode: lines.pointedNode
    property bool hasPage: false
    property alias canClose: close.enabled

    signal pointed(int nodeId)
    signal chosen(int nodeId)
    signal touched()
    signal moving(point scenePosition)

    property alias held: lines.held
    // Where the CSS part is in this item's coordinates. Empty while there is none.
    readonly property rect stylesBox: styles.visible && hasPage
        ? Qt.rect(content.x + styles.x, content.y + styles.y, styles.width, styles.height)
        : Qt.rect(0, 0, 0, 0)

    HoverHandler {
        onHoveredChanged: if (!hovered)
            lines.release()
    }
    signal closeRequested()

    // The visible part of the highlighted lines in this item's coordinates.
    readonly property rect matchBox: {
        const part = lines.matchBox
        return part.width > 0 && hasPage
             ? Qt.rect(content.x + lines.x + part.x, content.y + lines.y + part.y,
                       part.width, part.height)
             : Qt.rect(0, 0, 0, 0)
    }

    function revealMatch() {
        lines.revealMatch()
    }
    function showMatch() {
        lines.showMatch()
    }
    function follow(nodeId: int, part: real) {
        lines.follow(nodeId, part)
    }

    color: Theme.source

    PaneLabel {
        id: label

        anchors { left: parent.left; right: parent.right; top: parent.top }
        color: Theme.sourceLabel
        glyph: "code"
        title: qsTr("Source")
        kind: "HTML"

        FlatButton {
            id: close

            glyph: "close"
            label: qsTr("Close source")
            ink: Theme.labelInk
            onClicked: pane.closeRequested()
        }
    }

    ColumnLayout {
        id: content

        anchors { left: parent.left; right: parent.right; top: label.bottom; bottom: parent.bottom }
        spacing: 0
        visible: pane.hasPage

        SourceView {
            id: lines

            Layout.fillWidth: true
            Layout.fillHeight: true
            onPointed: (nodeId) => pane.pointed(nodeId)
            onChosen: (nodeId) => pane.chosen(nodeId)
            onTouched: pane.touched()
            onMoving: (scenePosition) => pane.moving(scenePosition)
        }
        StylesView {
            id: styles

            visible: pane.stylesModel !== null && pane.stylesModel.label !== ""
            model: pane.stylesModel
            Layout.fillWidth: true
            Layout.preferredHeight: implicitHeight
            Layout.maximumHeight: Math.min(implicitHeight, content.height / 2)
        }
    }

    EmptyPane {
        anchors.fill: content
        visible: !pane.hasPage
        color: Theme.source
        ink: Theme.sourceInk
        glyph: "code"
        title: qsTr("No page yet")
        text: qsTr("Enter an address to see the HTML here.")
        hint: qsTr("Point at a heading to find its code.")
    }
}
