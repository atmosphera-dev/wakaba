// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// Some choices, one of which is made. It shows the choice it is given and asks for
// another one.
//
// The Tab key stops once, at the choice that is made; Up and Down go to the next
// one and choose it.
GridLayout {
    id: list

    // The words for the choices, and which of them is made; -1 for none.
    property alias choices: repeater.model
    property int chosen: -1
    property string label

    signal choiceRequested(int index)

    function focusChosen() {
        (repeater.itemAt(Math.max(0, chosen)) as T.AbstractButton)
                ?.forceActiveFocus(Qt.TabFocusReason)
    }
    // Goes to another choice and makes it. The focus comes back if it was not made.
    function move(from: int, distance: int) {
        const to = (from + distance + repeater.count) % repeater.count
        const item = repeater.itemAt(to) as T.AbstractButton
        item?.forceActiveFocus(Qt.TabFocusReason)
        choiceRequested(to)
        if (chosen !== to)
            focusChosen()
    }

    columns: width >= 480 ? 3 : width >= 304 ? 2 : 1
    uniformCellWidths: true
    columnSpacing: 12
    rowSpacing: 4
    Layout.topMargin: 10
    Layout.bottomMargin: 10
    Layout.fillWidth: true
    Accessible.role: Accessible.Grouping
    Accessible.name: label

    Repeater {
        id: repeater

        T.AbstractButton {
            id: choice

            required property int index
            required property string modelData

            readonly property bool made: index === list.chosen

            text: modelData
            implicitHeight: 43
            leftPadding: 14
            rightPadding: 14
            focusPolicy: Qt.StrongFocus
            activeFocusOnTab: made || activeFocus || list.chosen < 0 && index === 0
            z: visualFocus ? 1 : 0
            Layout.fillWidth: true
            Accessible.role: Accessible.RadioButton
            Accessible.name: text
            Accessible.checkable: true
            Accessible.checked: made
            Keys.onUpPressed: list.move(index, -1)
            Keys.onDownPressed: list.move(index, 1)
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
            onClicked: list.choiceRequested(index)

            background: Rectangle {
                radius: Theme.matchRadius
                color: choice.made ? Theme.current : Theme.card
                border.width: choice.made ? 2 : 0
                border.color: Theme.blue

                FocusRing {
                    visible: choice.visualFocus
                }
            }
            contentItem: RowLayout {
                spacing: 12

                Rectangle {
                    implicitWidth: 18
                    implicitHeight: 18
                    radius: 9
                    color: "white"
                    border.width: 2
                    border.color: choice.made ? Theme.blue
                                              : Theme.choiceBorder

                    Rectangle {
                        anchors { fill: parent; margins: 5 }
                        visible: choice.made
                        radius: width / 2
                        color: parent.border.color
                    }
                }
                UiText {
                    text: choice.text
                    font: Theme.choiceFont
                    color: palette.text
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }
    }
}
