// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Words.js" as Words

// A paragraph on a leaf. Its color is the text color of the leaf.
UiText {
    id: paragraph

    // The text, with %1, %2 and so on for the values, which are shown in bold.
    property string words
    property list<string> values
    property real line: Theme.leafLine

    text: Words.filledBold(words, values)
    textFormat: Text.StyledText
    font: Theme.leafFont
    color: palette.text
    wrapMode: Text.Wrap
    verticalAlignment: Text.AlignTop
    topPadding: Theme.leafLeading
    lineHeight: line
    lineHeightMode: Text.FixedHeight
    Layout.topMargin: 12
    Layout.preferredHeight: Math.round(lineCount * line)
    Layout.fillWidth: true
    Accessible.role: Accessible.StaticText
    Accessible.name: Words.filled(words, values)
}
