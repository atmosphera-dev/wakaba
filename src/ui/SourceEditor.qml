// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

import "Fields.js" as Fields

// Takes what is typed into a piece of the source. It has the keyboard, the text and the cursor,
// but can't be seen: the line of the piece shows them; see SourceRow. The model has the methods
// startEdit(), edit(), endEdit() and cancelEdit() and the property editing of a SourceModel.
TextInput {
    id: editor

    property var model: null
    // The piece: see SourceModel.SpansRole. Without a node there is none.
    property int node: 0
    property string attribute
    property int start: 0
    readonly property bool active: node !== 0

    // With what an input method hasn't finished.
    readonly property string shownText: text.slice(0, cursorPosition) + preeditText
                                        + text.slice(cursorPosition)
    readonly property int shownCursor: cursorPosition + preeditText.length
    // Off for a moment again and again.
    property bool cursorOn: true

    // The keyboard goes on to the next piece, or the one before.
    signal passed(bool back)

    function isAt(span: var): bool {
        return active && span.node === node && span.attribute === attribute && span.start === start
    }
    // Starts with the cursor at the end. False when there is no such piece any more.
    function begin(span: var): bool {
        const words = model?.startEdit(span.node, span.attribute, span.start)
        if (words === undefined)
            return false
        text = words
        cursorPosition = text.length
        attribute = span.attribute
        start = span.start
        node = span.node
        forceActiveFocus(Qt.OtherFocusReason)
        return true
    }
    function selectTo(letter: int) {
        moveCursorSelection(letter, TextInput.SelectCharacters)
    }

    opacity: 0
    // The mouse is for the line below it.
    width: 0
    height: 0
    selectByMouse: false
    // Files that are written into an attribute are long. Nothing of them may get lost.
    maximumLength: 2000000000
    Accessible.name: attribute === "" ? qsTr("Text") : attribute

    // Not "active", which can still be true when the piece is gone.
    onShownTextChanged: if (node !== 0)
        model.edit(shownText)
    onModelChanged: node = 0
    // The text belongs to the piece. Nothing of a page stays here after it.
    onNodeChanged: if (node === 0)
        Fields.replaceText(editor, "")
    // Whoever does something else is done here.
    onActiveFocusChanged: if (!activeFocus && active)
        model.endEdit()
    onShownCursorChanged: {
        cursorOn = true
        blinking.restart()
    }

    Keys.onReturnPressed: model.endEdit()
    Keys.onEnterPressed: model.endEdit()
    Keys.onEscapePressed: model.cancelEdit()
    Keys.onTabPressed: passed(false)
    Keys.onBacktabPressed: passed(true)
    // There is only one line.
    Keys.onUpPressed: cursorPosition = 0
    Keys.onDownPressed: cursorPosition = length

    Connections {
        target: editor.model
        ignoreUnknownSignals: true

        function onEditingChanged() {
            if (!editor.model.editing)
                editor.node = 0
        }
    }
    Timer {
        id: blinking

        interval: Math.max(1, Application.styleHints.cursorFlashTime / 2)
        running: editor.active && Application.styleHints.cursorFlashTime > 0
        repeat: true
        onTriggered: editor.cursorOn = !editor.cursorOn
    }
}
