// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T

// The styles of the pointed element, written as a CSS rule. The model has the roles, methods
// and properties of StyleModel; insists only where a page can refuse.
Item {
    id: view

    property var model: null
    // While a color is being mixed the element should stay the same.
    readonly property bool mixing: mixer.opened
    // The same while something is typed.
    readonly property bool typing: model?.editing ?? false

    // The mixer is about to go, maybe from under the mouse.
    signal mixed(bool underMouse)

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
    // Another page has other colors, and other words in the new line.
    onModelChanged: {
        mixedRow = null
        Qt.callLater(newLine.startOver)
    }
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

            Item {
                width: parent.width
                height: 25

                UiText {
                    id: heading

                    text: "CSS"
                    font: Theme.paneKindFont
                    color: Theme.stylesHeading
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                UiText {
                    anchors { right: parent.right; baseline: heading.baseline }
                    visible: implicitWidth + 16 <= parent.width - heading.width
                    text: qsTr("Reload to undo all changes")
                    font: Theme.stylesHintFont
                    color: Theme.stylesHeading
                }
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
                    pieces: model.pieces
                    edited: model.edited
                    problem: model.problem
                    // Only rows of this kind have a color.
                    swatch: kind === "color" ? model.color : "transparent"
                    changed: model.changed
                    previous: model.previous
                    insists: model.insists ?? false
                    x: 20
                    width: content.width - x
                    onNumberMoved: (piece, number) => view.model.setPieceNumber(index, piece,
                                                                                number)
                    onTypingWanted: (piece) => view.model.startEdit(index, piece)
                    onTyped: (text) => view.model.edit(text)
                    onTypingEnded: view.model.endEdit()
                    onTypingCancelled: view.model.cancelEdit()
                    onUndoRequested: view.model.undo(index)
                    onMixRequested: (reason) => view.mix(style, index, reason)
                }
            }
            NewStyleLine {
                id: newLine

                x: 20
                width: content.width - x
                visible: view.model?.hasLine ?? false
                words: view.model?.lineText ?? ""
                problem: view.model?.lineProblem ?? ""
                typing: visible && view.typing && view.model.typesLine
                onWanted: view.model.startLine()
                onTyped: (text) => view.model.edit(text)
                onEnded: (byKey) => {
                    view.model.endEdit()
                    if (byKey && !view.model.hasLine)
                        add.forceActiveFocus(Qt.TabFocusReason)
                }
                onCancelled: {
                    view.model.cancelEdit()
                    add.forceActiveFocus(Qt.TabFocusReason)
                }
                onUndoRequested: view.model.undoLine()
            }
            LinkButton {
                id: add

                x: 20
                height: 29
                text: qsTr("+ Add a line")
                font: Theme.newLineFont
                // Taking the keyboard would end a line that is typed, and move this away
                // before the click.
                focusPolicy: Qt.TabFocus
                onClicked: view.model.startLine()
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
        onAboutToHide: view.mixed(hovered)
        onClosed: view.mixedRow = null
    }
    // Whatever is pressed here is meant for the element whose styles are seen. Only listens,
    // and lies above the rest because it would hear of nothing below.
    Item {
        anchors.fill: parent

        PointHandler {
            acceptedButtons: Qt.AllButtons
            onActiveChanged: {
                if (!active)
                    return
                const isIn = (item) => item.contains(item.mapFromItem(null, point.scenePosition))
                const field = view.Window.activeFocusItem
                if (view.typing && (isIn(add) || (field instanceof StyleField && isIn(field))))
                    return
                // The end of the typing, wherever it is.
                if (view.typing)
                    view.forceActiveFocus(Qt.MouseFocusReason)
                view.model?.choose()
            }
        }
    }
}
