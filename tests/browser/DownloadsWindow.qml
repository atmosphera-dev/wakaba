// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Wakaba
import Wakaba.Engine

// A page in a tab that can be closed, in a window that doesn't close by itself while
// something is being saved.
Window {
    id: window

    required property BrowsingContext context
    required property DownloadList downloads
    property url address
    property bool tabOpen: true
    property bool tabShown: true
    // Whether the user was asked and agreed to end the downloads.
    property bool sure: false

    signal closingQuestioned()

    width: 480
    height: 360
    visible: true
    onClosing: (close) => {
        if (downloads.saving > 0 && !sure) {
            close.accepted = false
            closingQuestioned()
        }
    }

    Loader {
        anchors.fill: parent
        active: window.tabOpen
        visible: window.tabShown
        sourceComponent: Page {
            context: window.context
            address: window.address
            view.downloads: window.downloads
        }
    }
}
