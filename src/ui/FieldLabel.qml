// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The name of a field, above it. The field itself tells it to assistive programs.
UiText {
    font: Theme.leafStrongFont
    color: palette.text
    verticalAlignment: Text.AlignTop
    topPadding: Theme.leafLeading
    lineHeight: Theme.leafLine
    lineHeightMode: Text.FixedHeight
    Layout.topMargin: 26
    Layout.bottomMargin: 8
    Layout.preferredHeight: Math.round(lineHeight)
    Accessible.ignored: true
}
