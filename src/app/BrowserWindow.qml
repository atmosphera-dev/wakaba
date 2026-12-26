// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Engine
import Wakaba.Ui

// A window without a profile, for now with one page that can't be left for an
// address of one's own.
Window {
    id: window

    required property BrowsingContext context
    property url address
    // What is said above the page, for example about downloads; see WindowView.
    property alias strips: windowView.strips

    readonly property PageView view: page.view
    readonly property LivePage livePage: reader.page

    width: 1440
    height: 900
    minimumWidth: 900
    minimumHeight: 560
    visible: true
    title: page.view.title === "" ? "Wakaba" : qsTr("%1 - Wakaba").arg(page.view.title)

    PageReader {
        id: reader

        view: page.view
    }

    WindowView {
        id: windowView

        readonly property string tabTitle: page.view.title || window.address.toString()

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
        onTabTitleChanged: tabs.setProperty(0, "title", tabTitle)

        address: page.view.shownAddress || window.address.toString()
        addressEditable: false
        canGoBack: page.view.canGoBack
        canGoForward: page.view.canGoForward
        canReload: hasPage
        onBackRequested: page.view.goBack()
        onForwardRequested: page.view.goForward()
        onReloadRequested: page.view.reload()
        onExplanationToggled: explained = !explained

        hasPage: window.address.toString() !== ""
        ownPage: page.view.ownPage
        darkPage: window.livePage?.dark ?? false
        glimpse: window.livePage?.glimpse ?? ""
        pointedBox: window.livePage?.pointedBox ?? Qt.rect(0, 0, 0, 0)
        pointedNode: window.livePage?.pointedNode ?? 0
        sourceModel: window.livePage?.sourceModel ?? null
        stylesModel: window.livePage?.stylesModel ?? null
        onPointed: (nodeId) => window.livePage?.pointFromSource(nodeId)
        onSourceChosen: (nodeId) => window.livePage?.showOnPage(nodeId)
        onSourceTouched: window.livePage?.touchSource()

        Page {
            id: page

            anchors.fill: parent
            focus: true
            context: window.context
            address: window.address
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
        value: windowView.held || windowView.mixing
    }
    Connections {
        target: page.view

        function onMouseMoving(scenePosition: point) {
            windowView.movePointer(scenePosition)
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
        function onFollowWanted(nodeId: int, part: real) {
            windowView.followSource(nodeId, part)
        }
    }
}
