// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The field in which a style is typed. It also shows what the page can't use, after the typing.
TextInput {
    id: field

    // What is there. The field tells what it should be, and gets it back from its owner.
    required property string words
    // Whether somebody types here. The keyboard comes as soon as this is set.
    required property bool typing
    property bool wrong: false
    property real maximumWidth: Infinity
    // Where in the text the cursor starts, or -1 for its end.
    property real startAt: -1

    signal typed(string text)
    // Clicked while nobody types here.
    signal wanted(real at)
    // Whether by a key, and not because the keyboard went elsewhere.
    signal ended(bool byKey)
    signal cancelled()

    function begin() {
        text = words
        cursorPosition = startAt < 0 ? length : positionAt(leftPadding + startAt, height / 2)
        forceActiveFocus(Qt.OtherFocusReason)
    }

    // Without a letter there still is a place to click at.
    width: Math.min(Math.max(contentWidth, 14) + leftPadding + rightPadding, maximumWidth)
    height: Theme.codeLine
    leftPadding: 4
    rightPadding: 4
    topPadding: Theme.codeLeading
    clip: contentWidth > width - leftPadding - rightPadding
    readOnly: !typing
    activeFocusOnTab: true
    selectByMouse: true
    font: Theme.codeFont
    color: wrong ? Theme.danger : Theme.changed
    selectionColor: Theme.editSelection
    selectedTextColor: color

    Component.onCompleted: typing ? begin() : text = words
    // This moves the cursor to the end, so the start has to come after it.
    onReadOnlyChanged: if (typing)
        begin()
    onWordsChanged: if (text !== words)
        text = words
    onTextChanged: if (typing && text !== words)
        typed(text)
    // Whoever does something else is done here.
    onActiveFocusChanged: if (!activeFocus && typing)
        ended(false)

    Keys.onReturnPressed: typing ? ended(true) : wanted(-1)
    Keys.onEnterPressed: typing ? ended(true) : wanted(-1)
    Keys.onEscapePressed: (event) => {
        event.accepted = typing
        if (typing)
            cancelled()
    }

    Rectangle {
        z: -1
        anchors { fill: parent; topMargin: 1; bottomMargin: 1 }
        radius: 4
        color: field.wrong ? Theme.notice : Theme.editField
        border.width: field.typing && !field.wrong ? 2 : 1
        border.color: field.wrong ? Theme.danger : field.typing ? Theme.focus : Theme.fieldBorder
    }
    TapHandler {
        enabled: !field.typing
        onTapped: (point) => field.wanted(point.position.x - field.leftPadding)
    }
}
