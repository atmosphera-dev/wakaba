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
    // Whether it is one of Wakaba's own pages.
    property bool ownPage: false
    readonly property alias mixing: styles.mixing
    property alias held: lines.held
    // The element of the line under the mouse, or 0.
    readonly property alias hoveredNode: lines.hoveredNode
    // Whether the lines moved since the mouse did; see SourceView.
    readonly property alias passing: lines.passing

    signal pointed(int nodeId, bool byMouse)
    signal chosen(int nodeId)
    signal touched()
    signal moving(point scenePosition)
    // The reason is Qt.TabFocusReason when the keyboard did it.
    signal closeRequested(int reason)

    // Where the CSS part is in this item's coordinates. Empty while there is none.
    readonly property rect stylesBox: styles.visible && hasPage
        ? Qt.rect(content.x + styles.x, content.y + styles.y, styles.width, styles.height)
        : Qt.rect(0, 0, 0, 0)

    // The visible part of the highlighted lines in this item's coordinates.
    readonly property rect matchBox: {
        const part = lines.matchBox
        return part.width > 0 && hasPage
             ? Qt.rect(content.x + lines.x + part.x, content.y + lines.y + part.y,
                       part.width, part.height)
             : Qt.rect(0, 0, 0, 0)
    }

    // Where the text of the first highlighted line ends in this item's coordinates.
    readonly property real matchTextEnd: content.x + lines.x + lines.matchTextEnd

    function focusClose(reason: int) {
        close.forceActiveFocus(reason)
    }
    function revealMatch() {
        lines.revealMatch()
    }
    function showMatch() {
        content.ensurePolished()
        lines.showMatch()
    }
    function follow(nodeId: int, part: real) {
        lines.follow(nodeId, part)
    }
    function place(): var {
        return lines.place()
    }
    function goToPlace(place: var) {
        lines.goToPlace(place)
    }
    function resetPointer() {
        lines.passing = true
        lines.release()
    }

    color: Theme.source

    HoverHandler {
        onHoveredChanged: if (!hovered)
            lines.release()
    }

    PaneLabel {
        id: label

        anchors { left: parent.left; right: parent.right; top: parent.top }
        color: Theme.sourceLabel
        glyph: "code"
        title: qsTr("Source")
        kind: pane.ownPage ? "HTML / Wakaba" : "HTML"

        FlatButton {
            id: close

            glyph: "close"
            label: qsTr("Close source")
            ink: Theme.labelInk
            onClicked: pane.closeRequested(visualFocus ? Qt.TabFocusReason : Qt.OtherFocusReason)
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
            onPointed: (nodeId, byMouse) => {
                if (!pane.mixing)
                    pane.pointed(nodeId, byMouse)
            }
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
