// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The mark with the name beside it.
RowLayout {
    // Only the mark, where there is no room for the name.
    property bool slim: false

    spacing: Theme.controlGap
    Accessible.role: Accessible.StaticText
    Accessible.name: name.text

    BrandMark {}

    UiText {
        id: name

        visible: !parent.slim
        text: "Wakaba"
        font: Theme.brandFont
        Accessible.ignored: true
    }
}
