// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Text in the look of the window. It never interprets markup by itself: names,
// titles and code come from outside.
Text {
    color: Theme.ink
    font: Theme.bodyFont
    textFormat: Text.PlainText
    renderType: Text.NativeRendering
    verticalAlignment: Text.AlignVCenter
}
