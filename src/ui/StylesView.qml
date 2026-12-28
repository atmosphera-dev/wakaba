// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T

// The styles of the pointed element, written as a CSS rule. The model has the
// roles property, value, kind, number, unit, color, previous and, where a page can
// refuse, insists, the methods setNumber(row, value), setColor(row, color) and
// undo(row), choose() for the moment when the kid starts to work with the element, and
// the property label.
Item {
    id: view

    property var model: null
    // While a color is being mixed the element should stay the same.
    readonly property bool mixing: mixer.opened

    // The row whose color is being mixed.
    property StyleRow mixedRow: null
    property int mixedIndex: -1

    function mix(row: StyleRow, index: int, reason: int) {
        model.choose()
        mixer.openReason = reason
        mixedIndex = index
        mixedRow = mixedRow === row ? null : row
    }

    onMixedRowChanged: mixedRow ? mixer.open() : mixer.close()
    // Another page has other colors.
    onModelChanged: mixedRow = null
    // The mixer is above the window and would stay.
    onVisibleChanged: if (!visible)
        mixedRow = null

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

        Scrolling {
            id: scrolling

            target: scroller
        }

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
                    onMixRequested: (reason) => view.mix(style, index, reason)
                }
            }
            CodeText {
                height: Theme.codeLine
                text: "}"
            }
        }
    }

    // Stands on the line above the rule, so that both can be seen.
    ColorMixer {
        id: mixer

        readonly property point corner: {
            // Where the view is in the swatch changes with these.
            const moves = [scroller.contentY, scrolling.shift, view.width, view.height]
            return moves && parent ? parent.mapFromItem(view, 23, -9) : Qt.point(0, 0)
        }

        parent: view.mixedRow?.swatchButton ?? view
        x: corner.x
        y: corner.y - height
        width: Math.min(376, view.width - 28)
        color: view.mixedRow?.swatch ?? "black"
        onMoved: (color) => view.model.setColor(view.mixedIndex, color)
        onFinished: view.mixedRow?.swatchButton.forceActiveFocus(openReason)
        onClosed: view.mixedRow = null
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
