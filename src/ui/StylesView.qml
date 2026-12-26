// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T

// The styles of the pointed element, written as a CSS rule. The model has the
// roles property, value, kind, number, unit, color, previous and, where a page can
// refuse, insists, the methods
// setNumber(row, value) and undo(row), choose() for the moment when the kid starts to work
// with the element, and the property label.
Item {
    id: view

    property var model: null

    implicitHeight: content.implicitHeight + 30

    Rectangle {
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 1
        color: Theme.stylesLine
    }

    Flickable {
        id: scroller

        anchors { fill: parent; topMargin: 1 }
        contentWidth: width
        contentHeight: content.implicitHeight + 29
        clip: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        pixelAligned: true
        T.ScrollBar.vertical: ThinScrollBar {}

        // Not a layout, which would round the height of every line.
        Column {
            id: content

            x: Theme.panePadding
            y: 12
            width: scroller.width - 2 * x

            UiText {
                text: "CSS"
                font: Theme.paneKindFont
                color: Theme.stylesHeading
                height: 25
                bottomPadding: 5
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Row {
                CodeText {
                    height: Theme.codeLine
                    text: view.model?.label ?? ""
                    font: Theme.codeTagFont
                    color: Theme.tag
                }
                CodeText {
                    height: Theme.codeLine
                    text: " {"
                }
            }
            Repeater {
                model: view.model

                StyleRow {
                    id: style

                    required property int index
                    required property var model

                    name: model.property
                    value: model.value
                    kind: model.kind
                    // Only rows of these kinds have a number or a color.
                    number: kind === "number" ? model.number : 0
                    unit: model.unit
                    swatch: kind === "color" ? model.color : "transparent"
                    previous: model.previous
                    insists: model.insists ?? false
                    x: 20
                    width: content.width - x
                    onNumberMoved: (number) => view.model.setNumber(index, number)
                    onUndoRequested: view.model.undo(index)
                }
            }
            CodeText {
                height: Theme.codeLine
                text: "}"
            }
        }
    }

    // Whatever is pressed here is meant for the element whose styles are seen. Only listens,
    // and lies above the rest because it would hear of nothing below.
    Item {
        anchors.fill: parent

        PointHandler {
            acceptedButtons: Qt.AllButtons
            onActiveChanged: if (active)
                view.model?.choose()
        }
    }
}
