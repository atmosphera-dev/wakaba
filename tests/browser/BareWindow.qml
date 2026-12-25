// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba
import Wakaba.Engine

// Only a page, so that places in the window are places in the page.
Window {
    id: window

    required property BrowsingContext context
    property url address

    visible: true

    Page {
        anchors.fill: parent
        focus: true
        context: window.context
        address: window.address
    }
}
