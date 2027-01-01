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
    // Whether it can be opened now, in a tab of its own.
    property bool canOpenLink: false
    property bool hasPicture: false
    property bool canCopy: false
    // Whether text can be typed there.
    property bool takesText: false
    property bool canPaste: false

    signal showSourceRequested()
    // The places of the bar where it can be opened as well; see ProfileEntries.
    property var places: []
    // While Alt is held, what opens a link does it in a new window.
    readonly property alias inNewWindow: alt.held

    signal openLinkRequested(bool inNewWindow)
    signal openInPlaceRequested(int kind, string name, bool inNewWindow)
    signal copyLinkRequested()
    signal copyPictureRequested()
    signal copyRequested()
    signal pasteRequested()
    signal backRequested()
    signal forwardRequested()
    signal reloadRequested()

    // What shows something else waits until the menu is closed, which gives the keyboard back.
    property var chosen: null
    function choose(action: var) {
        if (visible)
            chosen = action
        else
            action()
    }

    title: qsTr("Page menu")
    onAboutToShow: chosen = null
    onClosed: {
        const action = chosen
        chosen = null
        if (action)
            action()
    }

    // The entry of the list.
    delegate: MenuEntry {
        readonly property PlacesMenu opens: subMenu as PlacesMenu

        offered: opens?.offered ?? true
        glyph: opens?.glyph ?? ""
    }

    AltKey {
        id: alt

        watching: menu.visible
    }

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
        offered: menu.hasLink && menu.canOpenLink
        text: menu.inNewWindow ? qsTr("Open in new window") : qsTr("Open in new tab")
        glyph: menu.inNewWindow ? "window" : "popup"
        onTriggered: {
            const inNewWindow = menu.inNewWindow
            menu.choose(() => menu.openLinkRequested(inNewWindow))
        }
    }
    PlacesMenu {
        objectName: "placesMenu"
        offered: menu.hasLink && menu.canOpenLink && places.length > 0
        title: menu.inNewWindow ? qsTr("New window in profile...") : qsTr("Open in profile...")
        glyph: "profile"
        places: menu.places
        inNewWindow: menu.inNewWindow
        onChosen: (kind, name) => {
            const inNewWindow = menu.inNewWindow
            menu.choose(() => menu.openInPlaceRequested(kind, name, inNewWindow))
        }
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
