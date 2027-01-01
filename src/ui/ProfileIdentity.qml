// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

RowLayout {
    id: identity

    required property string handle
    required property url picture

    spacing: 16
    Layout.topMargin: 24
    Layout.fillWidth: true
    RoundedPicture {
        source: identity.picture
        radius: 14
        Layout.preferredWidth: 64
        Layout.preferredHeight: 64
    }
    LeafHeading {
        section: true
        text: identity.handle
    }
}
