// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Wakaba.Engine
import Wakaba.Ui

// Connects an owner to a WindowView. Neither the owner nor this wiring knows which window
// they are in.
Item {
    id: browser

    objectName: "browsingView"
    required property WindowView surface
    required property BrowsingOwner owner
    property bool hasRecords: false
    property bool hasSettings: false
    // The page slot is hidden in an empty tab. Menus and shortcuts are not
    // page content and must keep working then.
    parent: surface
    property BrowsingOwner displayedOwner: null
    property bool complete: false
    readonly property PageView view: displayedOwner?.view ?? null
    readonly property LivePage livePage: displayedOwner?.livePage ?? null
    readonly property PageTarget target: displayedOwner?.target ?? null
    readonly property PageSearch search: view?.search ?? null
    readonly property PageFullScreen fullScreen: view?.fullScreen ?? null
    // How often a page has filled the screen here. Each time the kid is told.
    property int timesFilled: 0

    // A link should be opened in the same place, but in a window of its own.
    signal linkWindowRequested(url address)
    // Or in another place of the bar, here or in a new window; see ProfileEntries.
    signal linkPlaceRequested(url address, int kind, string name, bool inNewWindow)

    function showOwner() {
        displayedOwner?.leaveSurface()
        menu.close()
        displayedOwner = owner
        if (displayedOwner)
            displayedOwner.showOn(surface)
        else
            emptySurface()
    }
    // Nothing that was typed or chosen stays there without an owner, as with a locked profile.
    function emptySurface() {
        surface.putAddressDraft(undefined)
        surface.goToSourcePlace(undefined)
        surface.resetPointer()
    }
    function closeTransient() {
        fullScreen?.leave()
        about.close()
        menu.close()
        surface.closeMenu()
        menu.page = null
    }
    function retireOwner(retiring: BrowsingOwner) {
        if (displayedOwner !== retiring)
            return
        closeTransient()
        displayedOwner.leaveSurface()
        displayedOwner = null
        emptySurface()
    }
    function stop() {
        displayedOwner?.stop()
    }
    function focusPage() {
        displayedOwner?.current?.takeFocus()
    }
    // The site records and the settings lie over the pages. Whatever acts on a page or a tab
    // goes back there first, so that the kid sees what it does, and is told whether it had
    // to. Nothing happens to them while something else takes the whole window. A page that fills
    // the screen hides the bars, so it gives that back.
    function withPages(action: var) {
        if (!displayedOwner || surface.covered)
            return
        fullScreen?.leave()
        const cameBack = surface.placeShown
        if (cameBack) {
            surface.placeLeft()
            focusPage()
        }
        action(cameBack)
    }
    // Only the page is searched, so it has to be seen. A question in it comes first.
    function searchPage(action: var) {
        withPages(() => {
            if (!view || displayedOwner.current.asking)
                return
            surface.showPage()
            action(search)
        })
    }
    onOwnerChanged: if (complete)
        showOwner()
    Component.onCompleted: {
        complete = true
        showOwner()
    }

    Binding {
        target: browser.surface
        property: "hasRecords"
        value: browser.hasRecords
    }
    Binding {
        target: browser.surface
        property: "hasSettings"
        value: browser.hasSettings
    }
    Binding {
        target: browser.surface
        property: "tabs"
        value: browser.displayedOwner?.tabs ?? null
    }
    Binding {
        target: browser.surface
        property: "activeTab"
        value: browser.displayedOwner?.tabs.activeTab ?? 0
    }
    Binding {
        target: browser.surface
        property: "strips"
        value: browser.displayedOwner?.notices ?? []
    }
    Binding {
        target: browser.surface
        property: "address"
        value: browser.displayedOwner?.current?.address ?? ""
    }
    Binding {
        target: browser.surface
        property: "canGoBack"
        value: browser.view?.canGoBack ?? false
    }
    Binding {
        target: browser.surface
        property: "canGoForward"
        value: browser.view?.canGoForward ?? false
    }
    Binding {
        target: browser.surface
        property: "canReload"
        value: browser.surface.hasPage
    }
    Binding {
        target: browser.surface
        property: "loading"
        value: browser.view?.loading ?? false
    }
    Binding {
        target: browser.surface
        property: "popupBlocked"
        value: browser.displayedOwner?.tabs.popupBlocked ?? false
    }
    Binding {
        target: browser.surface
        property: "hasPage"
        value: !(browser.view?.empty ?? true)
    }
    Binding {
        target: browser.surface
        property: "ownPage"
        value: browser.view?.ownPage ?? false
    }
    Binding {
        target: browser.surface
        property: "findOpen"
        value: browser.search?.active ?? false
    }
    Binding {
        target: browser.surface
        property: "findText"
        value: browser.search?.words ?? ""
    }
    Binding {
        target: browser.surface
        property: "findCount"
        value: browser.search?.finished ? browser.search.count : -1
    }
    Binding {
        target: browser.surface
        property: "findIndex"
        value: browser.search?.current ?? 0
    }
    Binding {
        target: browser.surface
        property: "pageFullScreen"
        value: browser.fullScreen?.active ?? false
    }
    Binding {
        target: browser.surface
        property: "fullScreenSite"
        value: browser.fullScreen?.site ?? ""
    }
    Binding {
        target: browser.surface
        property: "fullScreenNoticeId"
        value: browser.timesFilled
    }
    Binding {
        target: browser.surface
        property: "darkPage"
        value: browser.livePage?.dark ?? false
    }
    Binding {
        target: browser.surface
        property: "glimpse"
        value: browser.livePage?.glimpse ?? ""
    }
    Binding {
        target: browser.surface
        property: "pointedBox"
        value: !browser.displayedOwner?.current?.asking && browser.livePage?.pointedBox
               || Qt.rect(0, 0, 0, 0)
    }
    Binding {
        target: browser.surface
        property: "pointedHidden"
        value: !browser.displayedOwner?.current?.asking && (browser.livePage?.pointedHidden ?? false)
    }
    Binding {
        target: browser.surface
        property: "pointedNode"
        value: browser.livePage?.pointedNode ?? 0
    }
    Binding {
        target: browser.surface
        property: "sourceModel"
        value: browser.livePage?.sourceModel ?? null
    }
    Binding {
        target: browser.surface
        property: "stylesModel"
        value: browser.livePage?.stylesModel ?? null
    }
    Connections {
        target: browser.surface

        function onTabChosen(tabId: int) {
            browser.withPages(() => browser.displayedOwner.tabs.choose(tabId))
        }
        function onTabCloseRequested(tabId: int) {
            browser.withPages(() => browser.displayedOwner.tabs.requestClose(tabId))
        }
        function onTabMoved(tabId: int, row: int) { browser.displayedOwner?.tabs.moveTo(tabId, row) }
        function onNewTabRequested() {
            browser.withPages(() => browser.displayedOwner.tabs.add())
        }
        function onBackRequested() { browser.view?.goBack() }
        function onForwardRequested() { browser.view?.goForward() }
        function onReloadRequested() { browser.view?.reload() }
        function onStopRequested() { browser.stop() }
        function onAddressEntered(text: string) { browser.displayedOwner?.go(text) }
        function onAddressLeft() {
            browser.stop()
            if (browser.surface.hasPage)
                browser.focusPage()
        }
        function onFindRequested() { browser.searchPage((search) => search.begin()) }
        function onFindEdited(text: string) {
            if (browser.search)
                browser.search.words = text
        }
        function onFindStepRequested(forward: bool) {
            if (forward)
                browser.search?.next()
            else
                browser.search?.previous()
        }
        function onFindCloseRequested() {
            browser.search?.end()
            browser.focusPage()
        }
        function onExplanationToggled() {
            browser.surface.explained = !browser.surface.explained
        }
        function onPopupOpenRequested() { browser.displayedOwner?.tabs.openBlockedPopup() }
        function onPopupDismissed() { browser.displayedOwner?.tabs.dismissBlockedPopup() }
        function onAboutRequested(byKeyboard: bool) { about.show(byKeyboard) }
        function onPointed(nodeId: int) { browser.livePage?.pointFromSource(nodeId) }
        function onCoveredChanged() {
            if (!browser.surface.covered)
                browser.displayedOwner?.takeKeyboard()
        }
        function onHeldChanged() {
            if (browser.surface.held)
                browser.livePage?.passBy()
        }
        function onSourceChosen(nodeId: int) { browser.livePage?.showOnPage(nodeId) }
        function onSourceTouched() { browser.displayedOwner?.sourceTouched() }
    }

    Connections {
        target: browser.search

        function onBegun() { browser.surface.focusFind(Qt.ShortcutFocusReason) }
    }
    Connections {
        target: browser.fullScreen

        function onEntered() { ++browser.timesFilled }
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

        property PageView page: null

        objectName: "pageMenu"
        canGoBack: browser.view?.canGoBack ?? false
        canGoForward: browser.view?.canGoForward ?? false
        hasLink: browser.target?.hasLink ?? false
        canOpenLink: (browser.target?.canFollow ?? false) && browser.surface.canAddTabs
                     && !browser.surface.covered && !browser.displayedOwner?.current?.asking
        hasPicture: browser.target?.hasPicture ?? false
        canCopy: browser.target?.canCopy ?? false
        takesText: browser.target?.takesText ?? false
        canPaste: browser.target?.canPaste ?? false
        onClosed: {
            page?.target.close()
            if (page === browser.view)
                browser.focusPage()
        }
        onShowSourceRequested: browser.displayedOwner?.showInSource()
        places: browser.surface.profileEntries.filter((place) => !place.selected)
        onOpenInPlaceRequested: (kind, name, inNewWindow) =>
            browser.linkPlaceRequested(browser.target.link, kind, name, inNewWindow)
        onOpenLinkRequested: (inNewWindow) => {
            if (inNewWindow)
                browser.linkWindowRequested(browser.target.link)
            else
                browser.displayedOwner.tabs.openLink(browser.target.link)
        }
        onCopyLinkRequested: browser.target.copyLink()
        onCopyPictureRequested: browser.target.copyPicture()
        onCopyRequested: browser.target.copy()
        onPasteRequested: browser.target.paste()
        onBackRequested: browser.view.goBack()
        onForwardRequested: browser.view.goForward()
        onReloadRequested: browser.view.reload()
    }
    Connections {
        target: browser.target

        function onAsked() {
            browser.displayedOwner.goingToSource = false
            browser.livePage?.notePlace(browser.target.position)
            menu.page = browser.view
            menu.popup(browser.view, browser.target.position)
        }
        function onChanged() {
            if (!browser.target.active)
                menu.close()
        }
    }
    onTargetChanged: menu.close()
    Connections {
        target: browser.displayedOwner

        function onClosingStarted() { browser.closeTransient() }
    }
    // A question about a file is above the page.
    Connections {
        target: browser.displayedOwner?.downloads ?? null

        function onRowsInserted() { browser.fullScreen?.leave() }
    }
    Shortcut {
        sequence: "Ctrl+T"
        autoRepeat: false
        onActivated: browser.withPages(() => browser.displayedOwner.tabs.add())
    }
    Shortcut {
        sequence: "Ctrl+W"
        autoRepeat: false
        onActivated: browser.withPages(() => {
            const tabs = browser.displayedOwner.tabs
            tabs.requestClose(tabs.activeTab)
        })
    }
    Shortcut {
        sequence: "Ctrl+Tab"
        onActivated: browser.withPages(() => browser.displayedOwner.tabs.chooseNext(1))
    }
    Shortcut {
        sequences: ["Ctrl+Shift+Tab", "Ctrl+Shift+Backtab"]
        onActivated: browser.withPages(() => browser.displayedOwner.tabs.chooseNext(-1))
    }
    Shortcut {
        sequence: "Ctrl+L"
        onActivated: browser.withPages((cameBack) => {
            // A question that waited there comes first.
            if (!cameBack || !browser.displayedOwner.current?.asking)
                browser.surface.focusAddress(Qt.ShortcutFocusReason)
        })
    }
    Shortcut {
        sequence: "Ctrl+F"
        autoRepeat: false
        onActivated: browser.searchPage((search) => search.begin())
    }
    Shortcut {
        sequence: "F3"
        onActivated: browser.searchPage((search) => search.next())
    }
    Shortcut {
        sequence: "Shift+F3"
        onActivated: browser.searchPage((search) => search.previous())
    }
    Shortcut {
        sequence: "Alt+Left"
        onActivated: browser.withPages(() => browser.view?.goBack())
    }
    Shortcut {
        sequence: "Alt+Right"
        onActivated: browser.withPages(() => browser.view?.goForward())
    }
    Shortcut {
        sequences: ["F5", "Ctrl+R"]
        autoRepeat: false
        onActivated: browser.withPages(() => browser.view?.reload())
    }
}
