// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// One side of a spread: its label and what is on it.
Rectangle {
    id: pane

    property string glyph
    property alias title: label.title
    // Whether it is the side of the page, or that of the source.
    property bool pageSide: false
    // What the button at the end of the label does. Without a text there is none.
    property string closeLabel
    default property alias content: slot.data
    property real contentMinimumWidth: 0
    readonly property real minimumWidth: Math.max(contentMinimumWidth, label.minimumWidth)

    signal closeRequested()

    color: pageSide ? Theme.leafPage : Theme.source
    palette.text: pageSide ? Theme.ink : Theme.sourceInk

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PaneLabel {
            id: label

            glyph: pane.glyph
            color: pane.pageSide ? Theme.pageLabel : Theme.sourceLabel
            Layout.fillWidth: true

            FlatButton {
                visible: pane.closeLabel !== ""
                glyph: "close"
                label: pane.closeLabel
                onClicked: pane.closeRequested()
            }
        }
        Item {
            id: slot

            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
}
