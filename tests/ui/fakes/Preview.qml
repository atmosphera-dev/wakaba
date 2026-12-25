// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// A window to look at the fake one in.
Window {
    id: preview

    property alias frame: view.frame

    width: 1440
    height: 900
    minimumWidth: 900
    minimumHeight: 560
    visible: true
    title: "Wakaba"

    FakeWindow {
        id: view

        anchors.fill: parent
        focus: true
    }
    // Only what is on the screen can be opened.
    Timer {
        interval: 100
        running: true
        onTriggered: view.settle()
    }
}
