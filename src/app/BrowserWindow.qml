// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Wakaba.Engine
import Wakaba.Ui

// A window without a profile.
Window {
    id: window

    required property BrowsingContext context
    // The page to open in the active tab, and where else to look when no connection to it
    // is possible.
    property url address
    property url otherAddress
    // What is said above the page, for example about downloads; see WindowView.
    property alias strips: windowView.strips

    // The tab that is shown. Null only while the window is made or closed.
    property TabPage current: null
    readonly property PageView view: current?.view ?? null
    readonly property LivePage livePage: current?.livePage ?? null

    function pageOf(tabId: int): TabPage {
        for (let row = 0; row < pages.count; ++row) {
            const page = pages.itemAt(row) as TabPage
            if (page?.tabId === tabId)
                return page
        }
        return null
    }
    // The window has one source side and one address field for all tabList.
    function showActiveTab() {
        const next = pageOf(tabList.activeTab)
        if (next === current)
            return
        if (current) {
            current.draft = windowView.addressDraft()
            current.sourcePlace = windowView.sourcePlace()
        }
        current = next
        if (!next)
            return
        windowView.putAddressDraft(next.draft)
        windowView.goToSourcePlace(next.sourcePlace)
        if (next.view.empty)
            windowView.focusAddress(Qt.OtherFocusReason)
        else if (!(activeFocusItem as FlatButton)?.visualFocus)
            next.forceActiveFocus(Qt.OtherFocusReason)
    }

    function go(text: string) {
        if (AddressEntry.open(text, view)) {
            current.forceActiveFocus(Qt.OtherFocusReason)
        } else {
            current.typed = text
            view.showNotAnAddress()
        }
    }
    function stop() {
        if (view?.loading)
            view.stop()
    }

    width: 1440
    height: 900
    minimumWidth: 900
    minimumHeight: 560
    visible: true
    title: !view || view.title === "" ? "Wakaba" : qsTr("%1 - Wakaba").arg(view.title)

    onAddressChanged: view?.open(address, otherAddress)
    Component.onCompleted: {
        tabList.add()
        if (address.toString() !== "") {
            view.open(address, otherAddress)
            current.forceActiveFocus(Qt.OtherFocusReason)
        }
    }

    WindowTabs {
        id: tabList

        onActiveTabChanged: window.showActiveTab()
        onEmptied: window.close()
    }

    WindowView {
        id: windowView

        anchors.fill: parent
        focus: true
        kind: Theme.WindowKind.NoProfile
        // Where nothing else needs it.
        Keys.onEscapePressed: window.stop()

        tabs: tabList
        activeTab: tabList.activeTab
        onTabChosen: (tabId) => tabList.choose(tabId)
        onTabCloseRequested: (tabId) => tabList.requestClose(tabId)
        onTabMoved: (tabId, row) => tabList.moveTo(tabId, row)
        onNewTabRequested: tabList.add()

        address: window.current?.address ?? ""
        canGoBack: window.view?.canGoBack ?? false
        canGoForward: window.view?.canGoForward ?? false
        canReload: hasPage
        loading: window.view?.loading ?? false
        onBackRequested: window.view.goBack()
        onForwardRequested: window.view.goForward()
        onReloadRequested: window.view.reload()
        onStopRequested: window.stop()
        onAddressEntered: (text) => window.go(text)
        onAddressLeft: {
            window.stop()
            if (hasPage)
                window.current.forceActiveFocus(Qt.OtherFocusReason)
        }
        onExplanationToggled: explained = !explained

        popupBlocked: tabList.popupBlocked
        onPopupOpenRequested: tabList.openBlockedPopup()
        onPopupDismissed: tabList.dismissBlockedPopup()

        hasPage: !(window.view?.empty ?? true)
        ownPage: window.view?.ownPage ?? false
        darkPage: window.livePage?.dark ?? false
        glimpse: window.livePage?.glimpse ?? ""
        pointedBox: window.livePage?.pointedBox ?? Qt.rect(0, 0, 0, 0)
        pointedNode: window.livePage?.pointedNode ?? 0
        sourceModel: window.livePage?.sourceModel ?? null
        stylesModel: window.livePage?.stylesModel ?? null
        onPointed: (nodeId) => window.livePage?.pointFromSource(nodeId)
        onSourceChosen: (nodeId) => window.livePage?.showOnPage(nodeId)
        onSourceTouched: window.livePage?.touchSource()

        Repeater {
            id: pages

            model: tabList

            TabPage {
                id: page

                anchors.fill: parent
                list: tabList
                context: window.context
                shown: window.current === page

                Binding {
                    target: page.view
                    property: "awake"
                    // In a narrow window the source can be there without the page.
                    value: page.shown && windowView.sides.source
                }
                Binding {
                    target: page.view
                    property: "mouseHeld"
                    // While a color is mixed, the element stays the same.
                    value: page.shown && (windowView.held || windowView.mixing)
                }
            }
        }
    }

    Connections {
        target: window.view

        function onMouseMoving(scenePosition: point) {
            windowView.movePointer(scenePosition)
        }
        // It may have ended where it began, and not at what was entered.
        function onArrived() {
            windowView.showAddress()
        }
        function onLoadingChanged() {
            if (!window.view.loading)
                windowView.showAddress()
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

    // These also work while the page has the keyboard.
    Shortcut {
        sequence: "Ctrl+T"
        autoRepeat: false
        onActivated: tabList.add()
    }
    Shortcut {
        sequence: "Ctrl+W"
        autoRepeat: false
        onActivated: tabList.requestClose(tabList.activeTab)
    }
    Shortcut {
        sequence: "Ctrl+Tab"
        onActivated: tabList.chooseNext(1)
    }
    Shortcut {
        sequences: ["Ctrl+Shift+Tab", "Ctrl+Shift+Backtab"]
        onActivated: tabList.chooseNext(-1)
    }
    Shortcut {
        sequence: "Ctrl+L"
        onActivated: windowView.focusAddress(Qt.ShortcutFocusReason)
    }
    Shortcut {
        sequence: "Alt+Left"
        onActivated: window.view.goBack()
    }
    Shortcut {
        sequence: "Alt+Right"
        onActivated: window.view.goForward()
    }
    Shortcut {
        sequences: ["F5", "Ctrl+R"]
        autoRepeat: false
        onActivated: window.view.reload()
    }
}
