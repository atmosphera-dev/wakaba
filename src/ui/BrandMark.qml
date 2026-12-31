// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The wakaba leaf, which is also an open book.
Image {
    source: "qrc:/logo/wakaba_mark.svg"
    sourceSize.width: 32
    fillMode: Image.PreserveAspectFit
    Accessible.role: Accessible.StaticText
    Accessible.name: "Wakaba"
}
