// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The mark with the name beside it.
RowLayout {
    spacing: Theme.controlGap
    Accessible.role: Accessible.StaticText
    Accessible.name: name.text

    BrandMark {}

    UiText {
        id: name

        text: "Wakaba"
        font: Theme.brandFont
        Accessible.ignored: true
    }
}
