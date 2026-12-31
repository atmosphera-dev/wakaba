// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The complete logo, or the name alone when the mark is already on the rail.
Image {
    property bool nameOnly: false

    source: nameOnly ? "qrc:/logo/wakaba_wordmark.svg" : "qrc:/logo/wakaba_lockup.svg"
    sourceSize.width: nameOnly ? 84 : 196
    fillMode: Image.PreserveAspectFit
    Accessible.role: Accessible.StaticText
    Accessible.name: "Wakaba"
}
