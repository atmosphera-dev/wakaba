// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

import "Numbers.js" as Numbers

// One style property of the pointed element, written as in CSS.
Item {
    id: row

    // The property's name, for example font-size.
    required property string name
    // As shown, for example 48px or #263653.
    required property string value
    // number, color or text.
    required property string kind
    required property real number
    required property string unit
    required property color swatch
    // The value before the change, empty when there was none.
    required property string previous
    // The page took the change but keeps its own value.
    property bool insists: false

    // The swatch, which a mixer can belong to.
    readonly property alias swatchButton: swatchButton

    signal numberMoved(real number)
    // The swatch was pressed; the reason is Qt.TabFocusReason with the keyboard.
    signal mixRequested(int reason)
    signal undoRequested()

    readonly property bool changed: previous !== ""
    readonly property string spokenName: name.replace("-", " ")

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
            NumberScrubber {
                visible: row.kind === "number"
                value: row.number
                minimumValue: Numbers.minimumFor(row.name)
                changed: row.changed
                label: qsTr("Drag %1").arg(row.spokenName)
                onMoved: (value) => row.numberMoved(value)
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
            CodeText {
                width: Math.min(implicitWidth, Math.max(0, row.width - x - end.width))
                text: row.kind === "number" ? row.unit : row.value
                color: row.kind === "color" && row.changed ? Theme.changed : Theme.sourceInk
                elide: Text.ElideRight
            }
            CodeText {
                id: end

                text: ";"
            }
        }

        // Goes under the line when there is no room beside it.
        Row {
            visible: row.changed
            height: Theme.codeLine

            // Takes no room; the others stand on its baseline, which is the code's.
            CodeText {
                id: base
            }
            UiText {
                anchors.baseline: base.baseline
                leftPadding: 16
                width: Math.min(implicitWidth, Math.max(0, row.width - undo.implicitWidth))
                elide: Text.ElideRight
                text: row.insists ? qsTr("This page insists on its own value")
                                  : qsTr("was %1").arg(row.previous)
                font: Theme.changeFont
                color: Theme.changed
            }
            T.Button {
                id: undo

                anchors.baseline: base.baseline
                // The room around the text is there for pointing, not to be seen.
                leftPadding: 16
                rightPadding: 6
                verticalPadding: 3
                implicitWidth: implicitContentWidth + leftPadding + rightPadding
                implicitHeight: implicitContentHeight + topPadding + bottomPadding
                text: qsTr("Undo")
                focusPolicy: Qt.StrongFocus
                activeFocusOnTab: true
                Accessible.name: qsTr("Undo %1").arg(row.spokenName)
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                onClicked: row.undoRequested()

                contentItem: UiText {
                    id: undoText

                    text: undo.text
                    font: Theme.changeFont
                    color: Theme.undo

                    Rectangle {
                        anchors {
                            left: parent.left
                            right: parent.right
                            top: parent.baseline
                            topMargin: 1
                        }
                        height: 1
                        color: undoText.color
                    }
                    FocusRing {
                        around: 0
                        visible: undo.visualFocus
                    }
                }
            }
        }
    }
}
