// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// What a side of the book says while there is no page.
Rectangle {
    id: pane

    property string title
    property string text
    property string hint
    property color ink: Theme.ink
    // The drawing above the title; without one it is the brand mark.
    property string glyph

    readonly property int drawing: 62

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * Theme.panePadding, implicitWidth)
        spacing: 12

        BrandMark {
            visible: pane.glyph === ""
            size: pane.drawing
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 8
        }
        Icon {
            visible: pane.glyph !== ""
            name: pane.glyph
            size: pane.drawing
            color: pane.ink
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 8
        }
        UiText {
            text: pane.title
            lineHeight: Theme.emptyTitleLine
            lineHeightMode: Text.FixedHeight
            Layout.preferredHeight: lineCount * lineHeight
            font: Theme.emptyTitleFont
            color: pane.ink
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        UiText {
            text: pane.text
            font: Theme.emptyTextFont
            color: pane.ink
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            verticalAlignment: Text.AlignTop
            topPadding: Theme.emptyTextLeading
            lineHeight: Theme.emptyTextLine
            lineHeightMode: Text.FixedHeight
            Layout.preferredHeight: lineCount * lineHeight
            Layout.fillWidth: true
            Layout.maximumWidth: 390
            Layout.alignment: Qt.AlignHCenter
        }
        UiText {
            visible: text !== ""
            text: pane.hint
            color: pane.ink
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
    }
}
