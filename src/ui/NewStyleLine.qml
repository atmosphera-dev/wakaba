// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

import "Fields.js" as Fields
import "StyleProblems.js" as Problems

// The field for a new line of CSS, like "letter-spacing: 3px".
Flow {
    id: line

    property alias words: field.words
    property alias typing: field.typing
    // What is wrong with it, or nothing.
    property string problem

    signal typed(string text)
    signal wanted()
    signal ended(bool byKey)
    signal cancelled()
    signal undoRequested()

    // For another page.
    function startOver() {
        Fields.replaceText(field, words)
    }

    // As far as it is written, the property.
    readonly property string styleName: words.split(":")[0].trim()

    Row {
        height: Theme.codeLine

        StyleField {
            id: field

            width: Math.min(270, line.width - end.width)
            words: ""
            typing: false
            wrong: line.problem !== ""
            Accessible.name: qsTr("New line of CSS")
            onTyped: (text) => line.typed(text)
            onWanted: (at) => {
                startAt = at
                line.wanted()
            }
            onEnded: (byKey) => line.ended(byKey)
            onCancelled: line.cancelled()

            CodeText {
                x: field.leftPadding
                visible: field.text === ""
                text: "letter-spacing: 3px"
                color: Theme.stylesHeading
                opacity: 0.6
            }
        }
        CodeText {
            id: end

            text: ";"
        }
    }
    Row {
        height: Theme.codeLine

        CodeText {
            id: base
        }
        UiText {
            anchors.baseline: base.baseline
            visible: text !== ""
            leftPadding: 16
            width: Math.min(implicitWidth, Math.max(0, line.width - undo.implicitWidth))
            elide: Text.ElideRight
            text: line.problem === "" ? "" : Problems.words(line.problem, line.styleName)
            font: Theme.changeFont
            color: Theme.danger
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
        LinkButton {
            id: undo

            anchors.baseline: base.baseline
            leftPadding: 16
            // The keyboard stays in the field, or the line would be gone before the click.
            focusPolicy: Qt.NoFocus
            activeFocusOnTab: false
            text: qsTr("Undo")
            Accessible.name: qsTr("Undo the new line")
            onClicked: line.undoRequested()
        }
    }
}
