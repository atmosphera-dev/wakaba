// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// What a side of the book says while there is no page.
Rectangle {
    id: pane

    property string title
    property string text
    // A second paragraph.
    property string moreText
    property string hint
    property color ink: Theme.ink
    // The drawing or the picture above the title; without them it is the logo.
    property string glyph
    property url picture

    readonly property int drawing: 62

    component Paragraph: UiText {
        visible: text !== ""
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

    LeafColumn {
        anchors.fill: parent
        widest: naturalWidth
        sideMargin: Theme.panePadding
        margin: Theme.panePadding
        centered: true
        spacing: 12

        Brand {
            visible: pane.glyph === "" && pane.picture.toString() === ""
            sourceSize.width: 264
            Layout.fillWidth: true
            Layout.maximumWidth: implicitWidth
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 8
        }
        RoundedPicture {
            visible: pane.picture.toString() !== ""
            source: pane.picture
            radius: 18
            Layout.preferredWidth: 70
            Layout.preferredHeight: 70
            Layout.alignment: Qt.AlignHCenter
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
        Paragraph {
            text: pane.text
        }
        Paragraph {
            text: pane.moreText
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
