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
    // Whether it is one of Wakaba's own pages.
    property bool ownPage: false
    readonly property alias mixing: styles.mixing

    signal pointed(int nodeId)
    // The reason is Qt.TabFocusReason when the keyboard did it.
    signal closeRequested(int reason)

    // The visible part of the highlighted lines in this item's coordinates.
    readonly property rect matchBox: {
        const part = lines.matchBox
        return part.width > 0 && hasPage
             ? Qt.rect(content.x + lines.x + part.x, content.y + lines.y + part.y,
                       part.width, part.height)
             : Qt.rect(0, 0, 0, 0)
    }

    function focusClose(reason: int) {
        close.forceActiveFocus(reason)
    }
    function revealMatch() {
        lines.revealMatch()
    }

    color: Theme.source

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
            onPointed: (nodeId) => {
                if (!pane.mixing)
                    pane.pointed(nodeId)
            }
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
