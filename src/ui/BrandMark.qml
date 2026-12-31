// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The wakaba leaf, which is also an open book.
FlatButton {
    label: qsTr("About Wakaba")
    Accessible.role: Accessible.Button
    tip: label
    hoverEnabled: true
    fill: hovered ? Theme.card : "transparent"
    horizontalPadding: 6
    topInset: 6
    bottomInset: 6
    contentItem: Image {
        source: "qrc:/logo/wakaba_mark.svg"
        sourceSize.width: 32
        fillMode: Image.PreserveAspectFit
        Accessible.ignored: true
    }
}
