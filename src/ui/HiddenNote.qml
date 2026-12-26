// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Says beside the source of an element why nothing is marked on the page.
Rectangle {
    id: note

    implicitWidth: words.implicitWidth + 18
    implicitHeight: 24
    radius: height / 2
    color: Theme.outline

    UiText {
        id: words

        anchors.centerIn: parent
        text: qsTr("Not visible on the page right now")
        font: Theme.profileStateFont
        color: Theme.onDeep
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
}
