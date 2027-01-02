// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Fields.js" as Fields

// The page owns the search. Only edits made here go back to it.
Item {
    id: bar

    required property string words
    required property int count
    required property int current
    readonly property bool separateCount: width < 310
    readonly property bool matches: words !== "" && count > 0
    readonly property string result: !words || count < 0 ? ""
                                     : count === 0 ? qsTr("No matches")
                                     : current > 0 ? qsTr("%1 of %2").arg(current).arg(count) : ""

    signal edited(string text)
    signal step(bool forward)
    signal dismissed()

    function takeFocus(reason: int) {
        field.forceActiveFocus(reason)
        field.selectAll()
    }
    function replaceWords() {
        Fields.replaceText(field, words)
    }

    implicitWidth: 404
    implicitHeight: Theme.paneLabel + (separateCount ? 24 : 0)
    onWordsChanged: if (field.text !== words) replaceWords()
    onVisibleChanged: if (!visible) Fields.replaceText(field, "")
    onResultChanged: if (visible && result) Accessible.announce(result, Accessible.Polite)
    Keys.onEscapePressed: dismissed()

    RowLayout {
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: Theme.paneLabel
        spacing: 0

        TextBox {
            id: field

            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredHeight: 31
            Layout.rightMargin: 10
            label: qsTr("Find in page")
            Accessible.description: bar.result
            font: Theme.fieldFont
            leftPadding: bar.separateCount ? 8 : 36
            rightPadding: bar.separateCount ? 8 : status.width + 18
            onTextEdited: bar.edited(text)
            Keys.onPressed: event => {
                if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !inputMethodComposing) {
                    event.accepted = true
                    if (bar.words)
                        bar.step(!(event.modifiers & Qt.ShiftModifier))
                }
            }
            Icon {
                anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
                name: "find"
                size: 18
                visible: !bar.separateCount
            }
            UiText {
                id: status

                anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                text: bar.result
                visible: !bar.separateCount
                font: Theme.controlFont
                color: bar.count === 0 ? Theme.danger : Theme.addressHint
                Accessible.ignored: true
            }
        }
        FlatButton {
            glyph: "up"
            label: qsTr("Previous match")
            tip: label
            enabled: bar.matches
            onClicked: bar.step(false)
        }
        FlatButton {
            glyph: "down"
            label: qsTr("Next match")
            tip: label
            enabled: bar.matches
            onClicked: bar.step(true)
        }
        FlatButton {
            glyph: "close"
            label: qsTr("Close search")
            tip: label
            onClicked: bar.dismissed()
        }
    }
    UiText {
        anchors { left: parent.left; bottom: parent.bottom; bottomMargin: 5 }
        visible: bar.separateCount
        text: bar.result
        font: status.font
        color: status.color
        Accessible.ignored: true
    }
}
