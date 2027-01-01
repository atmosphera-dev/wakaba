// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

import "Numbers.js" as Numbers
import "StyleProblems.js" as Problems

// One style property of the pointed element, written as in CSS.
Item {
    id: row

    // The property's name, for example font-size.
    required property string name
    // As shown, for example 48px or #263653.
    required property string value
    // number, color or text.
    required property string kind
    // The parts of the value; see StyleModel.PiecesRole.
    required property var pieces
    // The piece that somebody types into, or -1.
    property int edited: -1
    // What is wrong with what is typed, or nothing.
    property string problem
    required property color swatch
    required property bool changed
    // The value before the change, empty when there is none to show.
    required property string previous
    // The page took the change but keeps its own value.
    property bool insists: false

    // The swatch, which a mixer can belong to.
    readonly property alias swatchButton: swatchButton

    signal numberMoved(int piece, real number)
    // Somebody wants to type a piece.
    signal typingWanted(int piece)
    signal typed(string text)
    signal typingEnded()
    signal typingCancelled()
    // The swatch was pressed; the reason is Qt.TabFocusReason with the keyboard.
    signal mixRequested(int reason)
    signal undoRequested()

    readonly property string spokenName: name.replace("-", " ")

    // The keyboard goes back to the piece that was typed.
    onEditedChanged: {
        if (edited < 0 && lastEdited >= 0 && fieldHadKeyboard)
            values.itemAt(lastEdited)?.takeKeyboard()
        lastEdited = edited
        fieldHadKeyboard = false
    }
    property int lastEdited: -1
    // Whether it was ended with a key, and not by going elsewhere.
    property bool fieldHadKeyboard: false

    implicitHeight: flow.implicitHeight

    Flow {
        id: flow

        // Lines are not whole pixels high, but what is in them starts on a whole one.
        y: Math.ceil(row.y) - row.y
        width: row.width

        Row {
            id: line

            height: Theme.codeLine

            CodeText {
                text: row.name + ": "
            }
            Item {
                visible: row.kind === "color"
                width: Theme.swatch + 5
                height: line.height

                T.AbstractButton {
                    id: swatchButton

                    // Larger than what is seen, for pointing.
                    readonly property int reach: 6

                    anchors.verticalCenter: parent.verticalCenter
                    x: -reach
                    width: Theme.swatch + 2 * reach
                    height: Theme.swatch + 2 * reach
                    focusPolicy: Qt.StrongFocus
                    activeFocusOnTab: true
                    z: visualFocus ? 1 : 0
                    Accessible.name: qsTr("Mix %1").arg(row.spokenName)
                    Accessible.description: row.value
                    Keys.onReturnPressed: click()
                    Keys.onEnterPressed: click()
                    onClicked: row.mixRequested(visualFocus ? Qt.TabFocusReason
                                                            : Qt.OtherFocusReason)

                    contentItem: Item {
                        Rectangle {
                            anchors.centerIn: parent
                            width: Theme.swatch
                            height: Theme.swatch
                            radius: 2
                            color: "white"

                            // Squares show through a color that lets things show through.
                            Repeater {
                                model: row.swatch.a < 1 ? 2 : 0

                                Rectangle {
                                    required property int index

                                    readonly property int side: Math.floor(Theme.swatch / 2)

                                    x: index * side
                                    y: index * side
                                    width: side + 1
                                    height: side + 1
                                    color: Theme.swatchSquare
                                }
                            }
                            Rectangle {
                                anchors.fill: parent
                                radius: 2
                                color: row.swatch
                                border.width: 1
                                border.color: Theme.swatchBorder
                            }
                            FocusRing {
                                around: 2
                                visible: swatchButton.visualFocus
                            }
                        }
                    }
                }
            }
        }
        // By number, so that they stay while their value changes under the mouse.
        Repeater {
            id: values

            model: row.pieces.length

            Row {
                id: piece

                required property int index
                readonly property var part: row.pieces[index]
                        ?? { text: "", unit: "", number: 0, isNumber: false, wrong: false }
                readonly property bool typing: row.edited === index
                readonly property bool isField: typing || part.wrong
                property real startAt: -1

                function takeKeyboard() {
                    const next = part.wrong ? field : part.isNumber ? number : words
                    next.forceActiveFocus(Qt.TabFocusReason)
                }
                function startTyping(at: real) {
                    startAt = at
                    row.typingWanted(index)
                }

                height: Theme.codeLine

                NumberScrubber {
                    id: number

                    visible: piece.part.isNumber && !piece.isField
                    value: piece.part.number
                    minimumValue: Numbers.minimumFor(row.name)
                    changed: row.changed
                    label: qsTr("Drag %1").arg(row.spokenName)
                    onMoved: (value) => row.numberMoved(piece.index, value)
                    onTypingWanted: (at) => piece.startTyping(at)
                }
                TypeableText {
                    id: words

                    visible: !piece.part.isNumber && !piece.isField
                    width: Math.min(implicitWidth, Math.max(0, row.width - rest.width))
                    text: piece.part.text
                    changed: row.changed
                    label: qsTr("Change %1").arg(row.spokenName)
                    onTypingWanted: (at) => piece.startTyping(at)
                }
                StyleField {
                    id: field

                    visible: piece.isField
                    maximumWidth: row.width - rest.width
                    words: piece.part.text
                    typing: piece.typing
                    wrong: piece.part.wrong
                    startAt: piece.startAt
                    Accessible.name: row.spokenName
                    onTyped: (text) => row.typed(text)
                    onWanted: (at) => piece.startTyping(at)
                    onEnded: (byKey) => {
                        row.fieldHadKeyboard = byKey
                        row.typingEnded()
                    }
                    onCancelled: {
                        row.fieldHadKeyboard = true
                        row.typingCancelled()
                    }
                }
                CodeText {
                    id: rest

                    text: piece.part.unit + (piece.index < row.pieces.length - 1 ? " " : ";")
                }
            }
        }

        // Goes under the line when there is no room beside it.
        Row {
            visible: row.changed || row.problem !== ""
            height: Theme.codeLine

            // Takes no room; the others stand on its baseline, which is the code's.
            CodeText {
                id: base
            }
            UiText {
                anchors.baseline: base.baseline
                visible: text !== ""
                leftPadding: 16
                width: Math.min(implicitWidth, Math.max(0, row.width - undo.implicitWidth))
                elide: Text.ElideRight
                text: row.problem !== "" ? Problems.words(row.problem, row.name)
                    : row.insists ? qsTr("This page insists on its own value")
                    : row.previous !== "" ? qsTr("was %1").arg(row.previous) : ""
                font: Theme.changeFont
                color: row.problem !== "" ? Theme.danger : Theme.changed
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
            LinkButton {
                id: undo

                anchors.baseline: base.baseline
                leftPadding: 16
                text: qsTr("Undo")
                Accessible.name: qsTr("Undo %1").arg(row.spokenName)
                onClicked: row.undoRequested()
            }
        }
    }
}
