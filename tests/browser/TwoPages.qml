// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba
import Wakaba.Engine

// Two pages, one in front of the other, like tabs. The first one is hidden.
Window {
    id: window

    required property BrowsingContext context
    property url address
    property bool firstShown: false
    property alias first: hidden.view
    property alias second: shown.view

    visible: true

    Page {
        id: hidden

        anchors.fill: parent
        visible: window.firstShown
        context: window.context
        address: window.address
    }
    Page {
        id: shown

        anchors.fill: parent
        visible: !window.firstShown
        focus: true
        context: window.context
        address: window.address
    }
}
