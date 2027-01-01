// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// The one button of the window: an icon, a text, or both, beside or above each
// other. A button that shows only an icon needs a label.
T.Button {
    id: button

    // A consumer can ask scroll owners to reveal related controls together.
    property rect revealRectangle: Qt.rect(0, 0, width, height)

    property string glyph
    property real glyphSize: Theme.icon
    // A second, smaller icon after the text.
    property string trailingGlyph
    property color ink: Theme.ink
    property color fill: "transparent"
    // The border, if there should be one.
    property color edge: "transparent"
    // What it is called when the text doesn't say it.
    property string label: text
    property string tip
    property bool stacked: false
    property real gap: Theme.controlGap
    property real lineHeight: Theme.controlLine

    implicitWidth: Math.max(Theme.control, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(Theme.control, implicitContentHeight + topPadding + bottomPadding)
    horizontalPadding: Theme.controlPadding
    verticalPadding: 0
    font: Theme.controlFont
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true
    z: visualFocus ? 1 : 0

    Accessible.name: label
    Accessible.description: tip
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    readonly property color shownInk: enabled ? ink : Theme.dimInk

    background: Rectangle {
        radius: Theme.controlRadius
        color: button.fill
        border.width: button.edge.a > 0 ? 1 : 0
        border.color: button.edge

        FocusRing {
            visible: button.visualFocus
        }
    }

    contentItem: Item {
        implicitWidth: content.implicitWidth
        implicitHeight: content.implicitHeight

        GridLayout {
            id: content

            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width)
            flow: button.stacked ? GridLayout.TopToBottom : GridLayout.LeftToRight
            rows: button.stacked ? 2 : 1
            columns: button.stacked ? 1 : 3
            rowSpacing: 4
            columnSpacing: button.gap

            Icon {
                visible: button.glyph !== ""
                name: button.glyph
                size: button.glyphSize
                color: button.shownInk
                // Small icons take as much height, so that texts line up.
                Layout.preferredHeight: Theme.icon
                Layout.alignment: Qt.AlignCenter
            }
            UiText {
                visible: button.text !== ""
                text: button.text
                font: button.font
                color: button.shownInk
                horizontalAlignment: Text.AlignHCenter
                wrapMode: button.stacked ? Text.Wrap : Text.NoWrap
                verticalAlignment: Text.AlignTop
                topPadding: Theme.controlLeading
                lineHeight: button.lineHeight
                lineHeightMode: Text.FixedHeight
                // An elided text counts its lines by its height, so not that way round.
                Layout.preferredHeight: (button.stacked ? lineCount : 1) * lineHeight
                elide: button.stacked ? Text.ElideNone : Text.ElideRight
                Layout.alignment: Qt.AlignCenter
                Layout.fillWidth: true
            }
            Icon {
                visible: button.trailingGlyph !== ""
                name: button.trailingGlyph
                size: 16
                color: button.shownInk
                Layout.alignment: Qt.AlignCenter
            }
        }
    }

    Tip {
        text: button.tip
        shown: button.hovered || button.visualFocus
    }
}
