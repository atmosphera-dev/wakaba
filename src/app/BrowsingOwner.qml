// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Wakaba.Engine
import Wakaba.Ui

// A set of tabs and everything that lives as long as they do. Each place that is open in a
// window has one; the window shows one of them at a time.
FocusScope {
    id: owner

    objectName: "browsingOwner"
    required property BrowsingContext context
    property DownloadList downloads: DownloadList {}
    readonly property alias tabs: tabList
    // Whether the kid closed the source here.
    property bool sourceClosed: false
    // Whether names in .home are computers at home; see AddressEntry.
    property bool homeDomains: false
    property WindowView surface: null
    readonly property bool shown: surface !== null
    readonly property list<QtObject> notices: [
        InfoBar {
            objectName: "unprotectedNotice"
            width: parent?.width ?? 0
            visible: owner.context?.unprotected ?? false
            color: Theme.notice
            text: qsTr("Wakaba can't block ads and trackers: its lists for that are missing or damaged. Installing Wakaba again helps")
        },
        DownloadStrips {
            id: downloadStrips

            downloads: owner.downloads
            actionFill: owner.surface?.deep ?? Theme.onDeep
        }
    ]

    property TabPage current: null
    readonly property PageView view: current?.view ?? null
    readonly property LivePage livePage: current?.livePage ?? null
    readonly property PageTarget target: view?.target ?? null
    property bool goingToSource: false
    property url pendingAddress
    property url pendingOtherAddress
    // Instead of these, a text that is no address.
    property string pendingText
    property bool openingPending: false
    property bool retired: false

    signal closingStarted()
    // See WindowClosing.
    signal closingAsked(bool inPage)
    signal pagesReady(string round)
    signal downloadsReady(string round)
    signal stayed(string round)
    // See PageView.
    signal placesAsked(OtherPlaces places)
    signal placeChosen(int kind, string name, url address)

    // The admission boundary. Today's context readiness stays behind this
    // interface until filters-first supplies the stronger browsing contract.
    function contextForBrowsing(): BrowsingContext {
        return !retired && context?.ready ? context : null
    }
    readonly property BrowsingContext admittedContext: contextForBrowsing()

    function rememberPlace() {
        if (!current || !surface)
            return
        current.draft = surface.addressDraft()
        current.sourcePlace = surface.sourcePlace()
    }
    function leaveSurface() {
        rememberPlace()
        target?.close()
        downloadStrips.closeChooser()
        goingToSource = false
        rest.stop()
        surface?.resetPointer()
        if (surface)
            sourceClosed = surface.sourceClosed
        surface = null
    }
    function showOn(nextSurface: WindowView) {
        surface = nextSurface
        surface.sourceClosed = sourceClosed
        restorePlace()
        Qt.callLater(beginAtStart)
    }
    function beginWithSource(shown: bool) {
        sourceClosed = !shown
        if (surface)
            surface.sourceClosed = sourceClosed
    }
    function restorePlace() {
        if (!current || !surface)
            return
        surface.putAddressDraft(current.draft)
        surface.goToSourcePlace(current.sourcePlace)
        takeKeyboard()
    }
    function takeKeyboard() {
        // What is over the pages has it.
        if (!current || !surface || surface.covered || surface.placeShown)
            return
        if (current.asking) {
            surface.showPage()
            current.takeFocus()
        } else if (view.empty || view.startPage) {
            surface.focusAddress(Qt.OtherFocusReason)
        } else if (!(Window.window?.activeFocusItem as FlatButton)?.visualFocus) {
            current.takeFocus()
        }
    }
    function pageOf(tabId: int): TabPage {
        for (let row = 0; row < pages.count; ++row) {
            const page = pages.itemAt(row) as TabPage
            if (page?.tabId === tabId)
                return page
        }
        return null
    }
    function showActiveTab() {
        const next = pageOf(tabList.activeTab)
        if (!next || next === current)
            return
        rememberPlace()
        target?.close()
        goingToSource = false
        rest.stop()
        surface?.resetPointer()
        current = next
        restorePlace()
        openPending()
        Qt.callLater(beginAtStart)
    }
    function open(address: url, otherAddress: url) {
        if (retired)
            return
        pendingAddress = address
        pendingOtherAddress = otherAddress
        pendingText = ""
        openingPending = true
        openPending()
    }
    function openNotAnAddress(text: string) {
        if (retired)
            return
        pendingText = text
        openingPending = true
        openPending()
    }
    function sayNotAnAddress(page: TabPage, text: string) {
        page.typed = text
        page.view.showNotAnAddress()
    }
    // In a new tab. The one that is shown stays while its page asks something, or if it was
    // asked for later.
    function openFromOutside(address: url, otherAddress: url, text: string, started: real) {
        if (retired)
            return
        const tab = tabList.addStarted(started)
        const page = pageOf(tab)
        if (text !== "")
            sayNotAnAddress(page, text)
        else
            AddressEntry.openAttempts(address, otherAddress, homeDomains, page.view)
        if (!tabList.activeAsks() && !tabList.activeStartedAfter(started))
            tabList.choose(tab)
    }
    // What waited for this place, or comes from another one. It needs no new tab if there is
    // only an unused one.
    function openLink(address: url, otherAddress: url, text: string, started: real) {
        const isUnused = current && tabList.rowCount() === 1
                         && (view.empty || view.startPage) && !current.draft
        if (!isUnused) {
            openFromOutside(address, otherAddress, text, started)
            return
        }
        tabList.noteStarted(tabList.activeTab, started)
        if (text !== "")
            openNotAnAddress(text)
        else
            open(address, otherAddress)
    }
    // A new tab begins with the start page, in a place that has one. Later, because an address can
    // follow at once.
    function beginAtStart() {
        if (shown && view?.empty && !openingPending)
            view.openStartPage()
    }
    function openPending() {
        if (!view || !openingPending)
            return
        openingPending = false
        if (pendingText !== "")
            sayNotAnAddress(current, pendingText)
        else
            AddressEntry.openAttempts(pendingAddress, pendingOtherAddress, homeDomains, view)
        pendingAddress = ""
        pendingOtherAddress = ""
        pendingText = ""
        if (shown)
            current.takeFocus()
    }
    function go(text: string) {
        if (!view)
            return
        if (AddressEntry.open(text, homeDomains, view)) {
            current.takeFocus()
        } else {
            sayNotAnAddress(current, text)
        }
    }
    function stop() {
        if (view?.loading)
            view.stop()
    }
    function showInSource() {
        livePage?.showPlaceInSource()
    }
    function askPages(round: string) {
        closingStarted()
        closer.askPages(round)
    }
    function askDownloads(round: string) {
        closer.askDownloads(round)
    }
    // Leads back to the question that waits; closingAsked() follows.
    function showQuestion() {
        closer.showQuestion()
    }
    // Repeater-owned QObjects may be deleted later. Dispose their live data
    // synchronously, before the backend is allowed to request a native lock.
    function retire() {
        if (retired)
            return
        retired = true
        closingStarted()
        closer.reset()
        leaveSurface()
        openingPending = false
        pendingAddress = ""
        pendingOtherAddress = ""
        pendingText = ""
        current = null
        tabList.retire()
        downloads.retire()
    }
    function retirePages() {
        for (let row = 0; row < pages.count; ++row)
            (pages.itemAt(row) as TabPage)?.retire()
    }
    function resetClose() {
        closer.reset()
    }
    function sourceTouched() {
        goingToSource = false
        livePage?.touchSource()
    }
    function mouseMoving(scenePosition: point) {
        surface?.movePointer(scenePosition)
        if (goingToSource)
            rest.restart()
    }
    function showAddress() {
        surface?.showAddress()
    }
    function showMatch() {
        if (!shown)
            return
        goingToSource = true
        surface.showMatch()
    }

    visible: shown
    focus: shown
    Component.onCompleted: tabList.add()

    WindowTabs {
        id: tabList

        onActiveTabChanged: owner.showActiveTab()
        onRetiring: owner.retirePages()
    }
    WindowClosing {
        id: closer

        tabs: tabList
        downloads: owner.downloads
        actionFill: owner.surface?.deep ?? Theme.onDeep
        onPagesReady: (round) => owner.pagesReady(round)
        onDownloadsReady: (round) => owner.downloadsReady(round)
        onAsking: (inPage) => owner.closingAsked(inPage)
        onStayed: (round) => owner.stayed(round)
    }
    Repeater {
        id: pages

        model: tabList
        // A nested owner can finish before its parent gives the repeater a
        // visual parent. The active row then predates its page delegate.
        onItemAdded: owner.showActiveTab()
        TabPage {
            id: page

            anchors.fill: parent
            list: tabList
            context: owner.admittedContext
            shown: owner.shown && owner.current === page
            view.downloads: owner.downloads
            actionFill: owner.surface?.deep ?? Theme.onDeep
            onUsed: owner.goingToSource = false
            onAskingChanged: if (asking && shown)
                owner.surface.showPage()

            Connections {
                target: page.view

                function onPlacesAsked(places: OtherPlaces) { owner.placesAsked(places) }
                function onPlaceChosen(kind: int, name: string, address: url) {
                    owner.placeChosen(kind, name, address)
                }
            }
            Binding {
                target: page.view
                property: "awake"
                value: page.shown && (owner.surface?.sides.source ?? false)
            }
            Binding {
                target: page.view
                property: "mouseHeld"
                value: page.shown && (owner.surface.held || owner.surface.changing
                                      || owner.goingToSource)
            }
        }
    }
    Timer {
        id: rest

        interval: 800
        onTriggered: owner.goingToSource = false
    }
    Connections {
        target: owner.admittedContext

        function onStartPageChanged() {
            Qt.callLater(owner.beginAtStart)
        }
    }
    Connections {
        target: owner.view

        function onMouseMoving(scenePosition: point) {
            owner.mouseMoving(scenePosition)
        }
        function onArrived() {
            owner.showAddress()
        }
        function onLoadingChanged() {
            if (!owner.view.loading)
                owner.showAddress()
        }
    }
    Connections {
        target: owner.livePage

        function onChosen() {
            owner.surface?.forgetMovement()
        }
        function onRevealWanted() {
            owner.surface?.revealMatch()
        }
        function onShowWanted() {
            owner.showMatch()
        }
        function onFollowWanted(nodeId: int, part: real) {
            owner.surface?.followSource(nodeId, part)
        }
    }
}
