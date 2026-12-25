// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Text of the source, in lines of the same height everywhere.
UiText {
    font: Theme.codeFont
    color: Theme.sourceInk
    verticalAlignment: Text.AlignTop
    topPadding: Theme.codeLeading
    lineHeight: Theme.codeLine
    lineHeightMode: Text.FixedHeight
}
