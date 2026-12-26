// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// The menu of a page: first what only Wakaba has, then what fits the place that was
// clicked, then moving through pages. It says what is wanted and closes.
T.Menu {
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

    component Line: T.MenuSeparator {
        property bool offered: true

        implicitWidth: Theme.menuWidth
        implicitHeight: 11
        visible: offered
        height: offered ? implicitHeight : 0
        contentItem: Item {
            Rectangle {
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
                height: 1
                color: Theme.line
            }
        }
    }

    implicitWidth: Theme.menuWidth + leftPadding + rightPadding
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
    padding: 6
    margins: 6
    overlap: 0

    background: CardPlate {}
    contentItem: ListView {
        id: list

        implicitHeight: contentHeight
        model: menu.contentModel
        currentIndex: menu.currentIndex
        interactive: contentHeight > height
        clip: interactive
        Accessible.role: Accessible.PopupMenu
        Accessible.name: qsTr("Page menu")

        Scrolling {
            target: list
        }
    }

    PageMenuEntry {
        text: qsTr("Show in source")
        glyph: "code"
        ink: Theme.matchTag
        fill: Theme.match
        onTriggered: menu.showSourceRequested()
    }
    Line {
        offered: menu.hasLink || menu.hasPicture || menu.canCopy || menu.takesText
    }
    PageMenuEntry {
        offered: menu.hasLink && menu.canOpenTab
        text: qsTr("Open link in a new tab")
        glyph: "popup"
        onTriggered: menu.openLinkRequested()
    }
    PageMenuEntry {
        offered: menu.hasLink
        text: qsTr("Copy link")
        glyph: "link"
        onTriggered: menu.copyLinkRequested()
    }
    PageMenuEntry {
        offered: menu.hasPicture
        text: qsTr("Copy picture")
        glyph: "picture"
        onTriggered: menu.copyPictureRequested()
    }
    PageMenuEntry {
        offered: menu.canCopy
        text: qsTr("Copy")
        glyph: "copy"
        onTriggered: menu.copyRequested()
    }
    PageMenuEntry {
        offered: menu.takesText
        enabled: menu.canPaste
        text: qsTr("Paste")
        glyph: "paste"
        onTriggered: menu.pasteRequested()
    }
    Line {}
    PageMenuEntry {
        text: qsTr("Back")
        glyph: "back"
        enabled: menu.canGoBack
        onTriggered: menu.backRequested()
    }
    PageMenuEntry {
        text: qsTr("Forward")
        glyph: "forward"
        enabled: menu.canGoForward
        onTriggered: menu.forwardRequested()
    }
    PageMenuEntry {
        text: qsTr("Reload")
        glyph: "reload"
        enabled: menu.canReload
        onTriggered: menu.reloadRequested()
    }
}
