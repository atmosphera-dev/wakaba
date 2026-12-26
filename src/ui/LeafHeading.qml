// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The heading of a leaf, or of a section of it, with a drawing if it has one.
RowLayout {
    id: heading

    property alias text: words.text
    property bool section: false
    property alias font: words.font
    property real line: section ? Theme.sectionLine : Theme.leafTitleLine
    property string glyph
    property int glyphSize: 24

    spacing: 10
    Layout.fillWidth: true

    Icon {
        visible: heading.glyph !== ""
        name: heading.glyph
        size: heading.glyphSize
        color: words.color
        // Beside the first line.
        Layout.preferredHeight: heading.line
        Layout.alignment: Qt.AlignTop
    }
    UiText {
        id: words

        font: heading.section ? Theme.sectionFont : Theme.emptyTitleFont
        color: palette.text
        wrapMode: Text.Wrap
        lineHeight: heading.line
        lineHeightMode: Text.FixedHeight
        Layout.preferredHeight: lineCount * lineHeight
        Layout.fillWidth: true
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }
}
