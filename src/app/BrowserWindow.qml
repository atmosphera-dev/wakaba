// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Wakaba.Engine
import Wakaba.Ui

// A no-profile or guest window. Its tabs and closing follow the same flow.
Window {
    id: window

    required property BrowsingContext context
    property bool guest: false
    // The page to open in the active tab, and where else to look when no connection to it
    // is possible.
    property url address
    property url otherAddress
    // What is said above the page, like the downloads; see WindowView.
    property alias strips: windowView.strips
    property DownloadList downloads: DownloadList {}

    // The tab that is shown. Null only while the window is made or closed.
    property TabPage current: null
    readonly property PageView view: current?.view ?? null
    readonly property LivePage livePage: current?.livePage ?? null
    readonly property PageTarget target: view?.target ?? null
    // The user wants another window like this one, or the end of the program.
    signal noProfileWindowRequested()
    signal guestWindowRequested()
    signal quitRequested()
    // While the window is told to close: it asks something about that, or the user keeps it
    // open after all.
    signal closingAsked()
    signal stayed()

    // Quit collects agreements from every window before any of them closes.
    property bool preparingQuit: false
    property bool managedClosing: false
    signal closeRequested()
    signal closeReady()

    function prepareClose() {
        preparingQuit = true
        close()
    }
    function finishClose() {
        preparingQuit = false
        close()
    }
    function resetClose() {
        closer.reset()
        preparingQuit = false
    }
    // The kid asked for the source of something and is on the way there. What the mouse
    // crosses meanwhile is not meant.
    property bool goingToSource: false

    function showInSource() {
        livePage?.showPlaceInSource()
    }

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
            // The menu is about the last page.
            current.view.target.close()
        }
        goingToSource = false
        rest.stop()
        windowView.resetPointer()
        current = next
        if (!next)
            return
        windowView.putAddressDraft(next.draft)
        windowView.goToSourcePlace(next.sourcePlace)
        if (next.asking) {
            windowView.showPage()
            next.takeFocus()
        } else if (next.view.empty) {
            windowView.focusAddress(Qt.OtherFocusReason)
        } else if (!(activeFocusItem as FlatButton)?.visualFocus) {
            next.takeFocus()
        }
    }

    function go(text: string) {
        if (AddressEntry.open(text, view)) {
            current.takeFocus()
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
    onClosing: (close) => {
        if (managedClosing && !preparingQuit && !closer.agreed) {
            close.accepted = false
            closeRequested()
            return
        }
        if (!closer.agreed) {
            about.close()
            menu.close()
            windowView.closeMenu()
            closer.ask()
        }
        // Where there is nothing to ask, that is known at once.
        close.accepted = closer.agreed && !preparingQuit
    }
    Component.onCompleted: {
        tabList.add()
        if (address.toString() !== "") {
            view.open(address, otherAddress)
            current.takeFocus()
        }
    }

    WindowTabs {
        id: tabList

        onActiveTabChanged: window.showActiveTab()
        onWindowCloseWanted: window.close()
    }
    WindowClosing {
        id: closer

        tabs: tabList
        downloads: window.downloads
        preparing: window.preparingQuit
        actionFill: windowView.deep
        onCloseWanted: window.close()
        onReady: window.closeReady()
        onAsking: window.closingAsked()
        // The last page closed itself, but the window stays for a download.
        onStayed: {
            if (tabList.activeTab === 0)
                tabList.add()
            window.stayed()
        }
    }

    WindowView {
        id: windowView

        anchors.fill: parent
        focus: true
        kind: window.guest ? Theme.WindowKind.Guest : Theme.WindowKind.NoProfile
        // These places are connected with the profiles window, not here yet.
        hasRecords: false
        hasSettings: false
        // Where nothing else needs it.
        Keys.onEscapePressed: window.stop()

        tabs: tabList
        activeTab: tabList.activeTab
        onTabChosen: (tabId) => tabList.choose(tabId)
        onTabCloseRequested: (tabId) => tabList.requestClose(tabId)
        onTabMoved: (tabId, row) => tabList.moveTo(tabId, row)
        onNewTabRequested: tabList.add()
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
                window.current.takeFocus()
        }
        onExplanationToggled: explained = !explained

        popupBlocked: tabList.popupBlocked
        onPopupOpenRequested: tabList.openBlockedPopup()
        onPopupDismissed: tabList.dismissBlockedPopup()

        hasPage: !(window.view?.empty ?? true)
        ownPage: window.view?.ownPage ?? false
        darkPage: window.livePage?.dark ?? false
        glimpse: window.livePage?.glimpse ?? ""
        // Nothing is pointed at on a page that waits for an answer.
        pointedBox: !window.current?.asking && window.livePage?.pointedBox || Qt.rect(0, 0, 0, 0)
        onGuestWindowRequested: window.guestWindowRequested()
        onNoProfileWindowRequested: window.noProfileWindowRequested()
        onAboutRequested: (byKeyboard) => about.show(byKeyboard)
        onQuitRequested: window.quitRequested()

        pointedHidden: !window.current?.asking && (window.livePage?.pointedHidden ?? false)
        pointedNode: window.livePage?.pointedNode ?? 0
        sourceModel: window.livePage?.sourceModel ?? null
        stylesModel: window.livePage?.stylesModel ?? null
        onPointed: (nodeId) => window.livePage?.pointFromSource(nodeId)
        onHeldChanged: if (held)
            window.livePage?.passBy()
        onSourceChosen: (nodeId) => window.livePage?.showOnPage(nodeId)
        onSourceTouched: {
            window.goingToSource = false
            window.livePage?.touchSource()
        }

        Repeater {
            id: pages

            model: tabList

            TabPage {
                id: page

                anchors.fill: parent
                list: tabList
                context: window.context
                shown: window.current === page
                view.downloads: window.downloads
                actionFill: windowView.deep
                onUsed: window.goingToSource = false
                // In a narrow window the question would be behind the source.
                onAskingChanged: if (asking && shown)
                    windowView.showPage()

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
                    value: page.shown && (windowView.held || windowView.mixing
                                          || window.goingToSource)
                }
            }
        }
    }

    // Also works while the page has the keyboard.
    Shortcut {
        sequence: "F10"
        autoRepeat: false
        onActivated: windowView.toggleMenu()
    }

    AboutWakaba {
        id: wakaba
    }
    AboutCard {
        id: about

        facts: wakaba.facts
        licenses: wakaba.licenses
        licenseTextOf: (row) => wakaba.licenseText(row)
    }

    PageMenu {
        id: menu

        // The page it is about.
        property PageView page: null

        objectName: "pageMenu"
        canGoBack: window.view?.canGoBack ?? false
        canGoForward: window.view?.canGoForward ?? false
        hasLink: window.target?.hasLink ?? false
        hasPicture: window.target?.hasPicture ?? false
        canCopy: window.target?.canCopy ?? false
        takesText: window.target?.takesText ?? false
        canPaste: window.target?.canPaste ?? false
        onClosed: {
            page?.target.close()
            if (page === window.view)
                window.current?.takeFocus()
        }
        onShowSourceRequested: window.showInSource()
        onCopyLinkRequested: window.target.copyLink()
        onCopyPictureRequested: window.target.copyPicture()
        onCopyRequested: window.target.copy()
        onPasteRequested: window.target.paste()
        onBackRequested: window.view.goBack()
        onForwardRequested: window.view.goForward()
        onReloadRequested: window.view.reload()
    }
    Connections {
        target: window.target

        function onAsked() {
            window.goingToSource = false
            window.livePage?.notePlace(window.target.position)
            menu.page = window.view
            menu.popup(window.view, window.target.position)
        }
        function onChanged() {
            if (!window.target.active)
                menu.close()
        }
    }
    onTargetChanged: menu.close()
    Timer {
        id: rest

        // A mouse that rests on something else points at it again.
        interval: 800
        onTriggered: window.goingToSource = false
    }

    Connections {
        target: window.view

        function onMouseMoving(scenePosition: point) {
            windowView.movePointer(scenePosition)
            if (window.goingToSource)
                rest.restart()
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

        function onChosen() {
            windowView.forgetMovement()
        }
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
