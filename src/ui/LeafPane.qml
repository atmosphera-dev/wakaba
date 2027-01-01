// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// One sky-blue panel with its own heading and a scrolling body.
Rectangle {
    id: pane

    property string glyph
    property alias title: label.title
    default property alias content: slot.data
    property real contentMinimumWidth: 0
    readonly property real minimumWidth: Math.max(contentMinimumWidth, label.minimumWidth)

    color: Theme.leafPage
    palette.text: "#152f3c"

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PaneLabel {
            id: label

            glyph: pane.glyph
            color: Theme.sky
            Layout.fillWidth: true
        }
        Item {
            id: slot

            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
}
