// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Engine

Window {
    id: window

    required property BrowsingContext context
    property url address

    width: 1000
    height: 700
    visible: true
    title: "Wakaba"

    Page {
        anchors.fill: parent
        focus: true
        context: window.context
        address: window.address
    }
}
