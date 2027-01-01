// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The complete logo.
Image {
    source: "qrc:/logo/wakaba_lockup.svg"
    sourceSize.width: 196
    fillMode: Image.PreserveAspectFit
    Accessible.role: Accessible.StaticText
    Accessible.name: "Wakaba"
}
