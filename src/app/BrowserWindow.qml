// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Engine
import Wakaba.Ui

// A window without a profile, for now with one page.
Window {
    id: window

    required property BrowsingContext context
    property url address
    // What is said above the page, like the downloads; see WindowView.
    property alias strips: windowView.strips
    property DownloadList downloads: DownloadList {}

    readonly property PageView view: page.view
    readonly property LivePage livePage: reader.page
    readonly property PageTarget target: page.view.target
    // The kid asked for the source of something and is on the way there. What the mouse
    // crosses meanwhile is not meant.
    property bool goingToSource: false

    function showInSource() {
        livePage?.showPlaceInSource()
    }

    // What was typed last that is not an address. It is only kept here, for correcting.
    property string typed

    function go(text: string) {
        const address = AddressEntry.read(text)
        if (address.toString() === "") {
            typed = text
            page.view.showNotAnAddress()
        } else {
            page.view.open(address)
            page.forceActiveFocus(Qt.OtherFocusReason)
        }
    }

    width: 1440
    height: 900
    minimumWidth: 900
    minimumHeight: 560
    visible: true
    title: page.view.title === "" ? "Wakaba" : qsTr("%1 - Wakaba").arg(page.view.title)

    onClosing: (close) => {
        close.accepted = closer.agreed
        if (!closer.agreed)
            closer.ask()
    }
    WindowClosing {
        id: closer

        view: page.view
        downloads: window.downloads
        actionFill: windowView.deep
        onCloseWanted: window.close()
    }

    PageReader {
        id: reader

        view: page.view
    }

    WindowView {
        id: windowView

        // Only that page has no address.
        readonly property bool notAnAddress: ownPage && page.view.shownAddress === ""
        readonly property string tabTitle: page.view.title || page.view.address.toString()

        anchors.fill: parent
        focus: true
        kind: Theme.WindowKind.NoProfile

        tabs: ListModel {
            id: tabs

            ListElement { tabId: 1; title: ""; loading: false }
        }
        activeTab: 1
        canAddTabs: false
        canCloseTabs: false
        strips: [
            InfoBar {
                objectName: "unprotectedNotice"
                width: parent?.width ?? 0
                visible: window.context?.unprotected ?? false
                color: Theme.notice
                text: qsTr("Wakaba can't block ads and trackers: its lists for that are missing or damaged. Installing Wakaba again helps")
            },
            DownloadStrips {
                downloads: window.downloads
                actionFill: windowView.deep
            }
        ]
        onTabTitleChanged: tabs.setProperty(0, "title", tabTitle)

        address: notAnAddress ? window.typed
                              : page.view.shownAddress || page.view.address.toString()
        canGoBack: page.view.canGoBack
        canGoForward: page.view.canGoForward
        canReload: hasPage
        onBackRequested: page.view.goBack()
        onForwardRequested: page.view.goForward()
        onReloadRequested: page.view.reload()
        onAddressEntered: (text) => window.go(text)
        onExplanationToggled: explained = !explained

        hasPage: page.view.address.toString() !== "" || ownPage
        ownPage: page.view.ownPage
        darkPage: window.livePage?.dark ?? false
        glimpse: window.livePage?.glimpse ?? ""
        // Nothing is pointed at on a page that waits for an answer.
        pointedBox: !page.asking && window.livePage?.pointedBox || Qt.rect(0, 0, 0, 0)
        pointedNode: window.livePage?.pointedNode ?? 0
        sourceModel: window.livePage?.sourceModel ?? null
        stylesModel: window.livePage?.stylesModel ?? null
        onPointed: (nodeId) => window.livePage?.pointFromSource(nodeId)
        onSourceChosen: (nodeId) => window.livePage?.showOnPage(nodeId)
        onSourceTouched: {
            window.goingToSource = false
            window.livePage?.touchSource()
        }

        Page {
            id: page

            anchors.fill: parent
            focus: true
            context: window.context
            address: window.address
            view.downloads: window.downloads
            actionFill: windowView.deep
            onUsed: window.goingToSource = false
        }
    }

    PageMenu {
        id: menu

        objectName: "pageMenu"
        canGoBack: page.view.canGoBack
        canGoForward: page.view.canGoForward
        hasLink: window.target.hasLink
        hasPicture: window.target.hasPicture
        canCopy: window.target.canCopy
        takesText: window.target.takesText
        canPaste: window.target.canPaste
        onClosed: {
            window.target.close()
            page.forceActiveFocus(Qt.OtherFocusReason)
        }
        onShowSourceRequested: window.showInSource()
        onCopyLinkRequested: window.target.copyLink()
        onCopyPictureRequested: window.target.copyPicture()
        onCopyRequested: window.target.copy()
        onPasteRequested: window.target.paste()
        onBackRequested: page.view.goBack()
        onForwardRequested: page.view.goForward()
        onReloadRequested: page.view.reload()
    }
    Connections {
        target: window.target

        function onAsked() {
            window.goingToSource = false
            window.livePage?.notePlace(window.target.position)
            menu.popup(page.view, window.target.position)
        }
        function onChanged() {
            if (!window.target.active)
                menu.close()
        }
    }

    Binding {
        target: page.view
        property: "awake"
        // In a narrow window the source can be there without the page.
        value: windowView.sides.source
    }
    Binding {
        target: page.view
        property: "mouseHeld"
        // While a color is mixed, the element stays the same.
        value: windowView.held || windowView.mixing || window.goingToSource
    }
    Timer {
        id: rest

        // A mouse that rests on something else points at it again.
        interval: 800
        onTriggered: window.goingToSource = false
    }
    Connections {
        target: page.view

        function onMouseMoving(scenePosition: point) {
            windowView.movePointer(scenePosition)
            if (window.goingToSource)
                rest.restart()
        }
        function onLoadingChanged() {
            tabs.setProperty(0, "loading", page.view.loading)
        }
    }
    Connections {
        target: window.livePage

        function onRevealWanted() {
            windowView.revealMatch()
        }
        function onShowWanted() {
            window.goingToSource = true
            windowView.showMatch()
        }
        function onFollowWanted(nodeId: int, part: real) {
            windowView.followSource(nodeId, part)
        }
    }
}
