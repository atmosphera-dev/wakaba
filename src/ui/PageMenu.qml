// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The menu of a page: first what only Wakaba has, then what fits the place that was
// clicked, then moving through pages. It says what is wanted and closes.
PlainMenu {
    id: menu

    property bool canGoBack: false
    property bool canGoForward: false
    property bool canReload: true
    property bool hasLink: false
    // Whether a link can be opened in a tab of its own.
    property bool canOpenTab: false
    property bool hasPicture: false
    property bool canCopy: false
    // Whether text can be typed there.
    property bool takesText: false
    property bool canPaste: false

    signal showSourceRequested()
    signal openLinkRequested()
    signal copyLinkRequested()
    signal copyPictureRequested()
    signal copyRequested()
    signal pasteRequested()
    signal backRequested()
    signal forwardRequested()
    signal reloadRequested()

    title: qsTr("Page menu")

    MenuEntry {
        text: qsTr("Show in source")
        glyph: "code"
        ink: Theme.matchTag
        fill: Theme.match
        onTriggered: menu.showSourceRequested()
    }
    MenuLine {
        offered: menu.hasLink || menu.hasPicture || menu.canCopy || menu.takesText
    }
    MenuEntry {
        offered: menu.hasLink && menu.canOpenTab
        text: qsTr("Open link in a new tab")
        glyph: "popup"
        onTriggered: menu.openLinkRequested()
    }
    MenuEntry {
        offered: menu.hasLink
        text: qsTr("Copy link")
        glyph: "link"
        onTriggered: menu.copyLinkRequested()
    }
    MenuEntry {
        offered: menu.hasPicture
        text: qsTr("Copy picture")
        glyph: "picture"
        onTriggered: menu.copyPictureRequested()
    }
    MenuEntry {
        offered: menu.canCopy
        text: qsTr("Copy")
        glyph: "copy"
        onTriggered: menu.copyRequested()
    }
    MenuEntry {
        offered: menu.takesText
        enabled: menu.canPaste
        text: qsTr("Paste")
        glyph: "paste"
        onTriggered: menu.pasteRequested()
    }
    MenuLine {}
    MenuEntry {
        text: qsTr("Back")
        glyph: "back"
        enabled: menu.canGoBack
        onTriggered: menu.backRequested()
    }
    MenuEntry {
        text: qsTr("Forward")
        glyph: "forward"
        enabled: menu.canGoForward
        onTriggered: menu.forwardRequested()
    }
    MenuEntry {
        text: qsTr("Reload")
        glyph: "reload"
        enabled: menu.canReload
        onTriggered: menu.reloadRequested()
    }
}
