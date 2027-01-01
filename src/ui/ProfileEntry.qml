// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

GridLayout {
    property alias label: caption.text
    property bool stacked: false

    Layout.fillWidth: true
    Layout.topMargin: stacked ? 22 : 18
    columns: !stacked && width >= 600 ? 2 : 1
    columnSpacing: 16
    rowSpacing: 8

    FieldLabel {
        id: caption
        Layout.topMargin: 0
        Layout.bottomMargin: 0
        Layout.preferredWidth: 158
    }
}
