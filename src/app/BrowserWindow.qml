// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Wakaba.Engine
import Wakaba.Window
import Wakaba.Ui

// The one kind of window. Each place that is open in it has its own tabs, and the place that
// is selected in the bar shows them.
Window {
    id: window

    required property WindowEntries entries
    required property ProfilesController controller
    // Of the program.
    required property ProfileHolders holders
    required property EntryClosing closing
    required property ComputerSettings computer
    property alias welcoming: shell.welcoming

    // The one that is shown. None for a locked profile.
    property BrowsingOwner currentOwner: null
    readonly property TabPage current: currentOwner?.current ?? null
    readonly property PageView view: currentOwner?.view ?? null
    readonly property LivePage livePage: currentOwner?.livePage ?? null
    readonly property WindowTabs tabs: currentOwner?.tabs ?? null
    readonly property DownloadList downloads: currentOwner?.downloads ?? null
    readonly property BrowsingContext context: currentOwner?.context ?? null
    readonly property ProfileSettingsEditor settings: (currentOwner as EntryTabs)?.settings ?? null
    readonly property SiteRecordsModel records: (currentOwner as EntryTabs)?.records ?? null

    // The lines between an element and its source, for Guest and No profile in this window.
    // A profile remembers that itself.
    property bool connectorLines: true
    function setConnectorLines(shown: bool) {
        if (settings)
            settings.setConnectorLines(shown)
        else
            connectorLines = shown
    }

    // Whether the site records or the settings ask something.
    property bool placeAsks: false
    // The files that are being saved from the selected profile, in all windows.
    property string savingNames
    function lookAtDownloads() {
        savingNames = holders.savingIn(entries.profileId).join(", ")
    }

    signal newWindowRequested()
    // A window with this place, one of WindowEntries.Kind, and a link that opens there.
    signal linkWindowRequested(int kind, var profile, url address)
    // The kid has to see this window.
    signal attentionWanted()

    function open(address: url, otherAddress: url) {
        currentOwner?.open(address, otherAddress)
    }
    function openNotAnAddress(text: string) {
        currentOwner?.openNotAnAddress(text)
    }
    function noteStarted(started: real) {
        tabs?.noteStarted(tabs.activeTab, started)
    }
    // Whether the kid fills in or is asked something over the pages.
    readonly property bool occupied: shell.creating || shell.picking || shell.pickingColor
                                     || pictureChooser.choosing || placeAsks
                                     || shell.managing && !shell.halfDeleted
    function canChangePlace(): bool {
        return !occupied && !(tabs?.activeAsks() ?? false)
    }
    // A new tab in the place that is selected, for another program. For a locked profile it
    // waits behind the lock page. False if a form lies over that: it would be forgotten there.
    function openFromOutside(address: url, otherAddress: url, text: string, started: real): bool {
        if (!current && shell.creating)
            return false
        if (!occupied) {
            presentation.closeTransient()
            shell.leavePages()
        }
        if (String(address) === "" && text === "")
            return true
        if (current)
            currentOwner.openFromOutside(address, otherAddress, text, started)
        else
            entries.addLink(address, otherAddress, text, started)
        return true
    }
    function ownerOf(entry: real): BrowsingOwner {
        for (let row = 0; row < owners.count; ++row) {
            const owner = owners.itemAt(row) as EntryTabs
            if (owner?.entryId === entry)
                return owner
        }
        return null
    }
    function kindOf(kind: int): int {
        return kind === WindowEntries.Profile ? Theme.WindowKind.Profiles
             : kind === WindowEntries.Guest ? Theme.WindowKind.Guest : Theme.WindowKind.NoProfile
    }
    function entryKindOf(kind: int): int {
        return kind === Theme.WindowKind.Profiles ? WindowEntries.Profile
             : kind === Theme.WindowKind.Guest ? WindowEntries.Guest : WindowEntries.NoProfile
    }
    function openLinkIn(address: url, kind: int, name: string, inNewWindow: bool) {
        const place = entryKindOf(kind)
        // Null for the others.
        const profile = controller.idOf(place === WindowEntries.Profile ? name : "")
        if (inNewWindow)
            linkWindowRequested(place, profile, address)
        else
            entries.openLink(place, profile, address)
    }
    // For the page about a site that a profile doesn't open: the places of the page menu.
    function offerPlaces(places: OtherPlaces, profile: string) {
        // Twice as large as in the page, for fine screens.
        const pictureSize = 84
        for (const place of shell.profileEntries) {
            if (place.kind === Theme.WindowKind.Profiles && controller.isHandleOf(place.name, profile))
                places.profile = place.name
            else
                places.add(place.kind, place.name, ProfileIcons.embedded(place.picture, pictureSize),
                           place.locked && place.lockProgress === ProfileButton.LockProgress.Done)
        }
    }
    // The page may be older than a change of the profiles. Then it is made again.
    function openInOffered(address: url, kind: int, name: string, owner: BrowsingOwner) {
        if (shell.profileEntries.some((place) => place.kind === kind && place.name === name))
            openLinkIn(address, kind, name, false)
        else
            owner.view.reload()
    }
    // Its first tab can come a little later than the place.
    onCurrentChanged: Qt.callLater(openWaiting)
    // What waits for this place, now that it is open.
    function openWaiting() {
        if (current)
            entries.openLinks()
    }
    // In an order in which the page of another profile, or one to unlock, is never there for
    // a moment.
    function showSelection() {
        const ofProfile = entries.kind === WindowEntries.Profile
        if (ofProfile)
            controller.show(entries.profile)
        shell.kind = kindOf(entries.kind)
        currentOwner = owners.itemAt(entries.selectedRow) as BrowsingOwner
        if (!ofProfile)
            controller.show(entries.profile)
        openWaiting()
    }
    function retire(entry: real) {
        const owner = ownerOf(entry)
        if (!owner)
            return
        presentation.retireOwner(owner)
        if (currentOwner === owner)
            currentOwner = null
        owner.retire()
    }
    // The question may be in another place, or behind another window.
    function showQuestion(entry: real, inPage: bool) {
        entries.show(entry)
        if (inPage)
            shell.leavePages()
        attentionWanted()
    }

    width: 1440
    height: 900
    minimumWidth: 480
    minimumHeight: 320
    visible: true
    title: !view || view.title === "" ? "Wakaba" : qsTr("%1 - Wakaba").arg(view.title)
    Component.onCompleted: {
        showSelection()
        // Another window may be saving something from the same profile.
        lookAtDownloads()
    }
    onClosing: (close) => {
        close.accepted = false
        closing.closeWindow(entries.window)
    }

    Connections {
        target: window.entries

        function onSelectionChanged() {
            window.showSelection()
            window.lookAtDownloads()
        }
        function onLinkWaitingChanged() { window.openWaiting() }
        function onLinkOpened(address: url, otherAddress: url, text: string, started: real) {
            window.currentOwner.openLink(address, otherAddress, text, started)
        }
        function onRetiring(entry: real) { window.retire(entry) }
    }
    Connections {
        target: window.holders

        function onSavingChanged() { window.lookAtDownloads() }
    }
    Connections {
        target: window.closing

        // All windows hear these, and the one that has the entry answers.
        function onPagesRequested(entry: real, round: string) {
            window.ownerOf(entry)?.askPages(round)
        }
        function onDownloadsRequested(entry: real, round: string) {
            window.ownerOf(entry)?.askDownloads(round)
        }
        function onResetRequested(entry: real) { window.ownerOf(entry)?.resetClose() }
        function onQuestionWanted(entry: real) { window.ownerOf(entry)?.showQuestion() }
        function onUnfinished(waiting: real) {
            if (waiting === window.entries.window)
                unfinished.open()
        }
        function onStayed() { unfinished.close() }
    }
    ProfilePictureChooser {
        id: pictureChooser

        controller: window.controller
        onReplacementChosen: (file) => shell.replacePicture(file)
    }
    T.Popup {
        id: unfinished

        parent: T.Overlay.overlay
        width: parent?.width ?? 0
        height: parent?.height ?? 0
        modal: true
        focus: true
        closePolicy: T.Popup.NoAutoClose
        onOpened: {
            window.attentionWanted()
            unfinishedCard.takeFocus()
        }
        contentItem: QuestionCard {
            id: unfinishedCard

            objectName: "unfinishedProfileLock"
            kind: unfinished.visible ? QuestionCard.Kind.EndSaving : QuestionCard.Kind.None
            message: qsTr("Locking is not finished. You can close the window anyway. The last changes may not be saved.")
            actionFill: shell.deep
            onAccepted: window.closing.closeAnyway()
            onDismissed: window.closing.stay()
        }
    }

    OtherPlaceKey {
        id: otherPlace
    }
    WindowFullScreen {
        id: screen

        target: window
        byPage: window.view?.fullScreen.active ?? false
        onPageEndWanted: window.view?.fullScreen.leave()
    }
    Shortcut {
        sequence: "F11"
        autoRepeat: false
        onActivated: screen.toggle()
    }
    // Before the page, which doesn't learn of it.
    Shortcut {
        sequence: "Escape"
        enabled: screen.byPage
        autoRepeat: false
        onActivated: window.view.fullScreen.leave()
    }

    ShellView {
        id: shell

        anchors.fill: parent
        focus: true
        controller: window.controller
        downloadName: window.savingNames
        kind: Theme.WindowKind.NoProfile
        guestIcon: window.computer.guestIcon
        noProfileIcon: window.computer.noProfileIcon
        pickModeIcon: (kind, id) => {
            if (kind === Theme.WindowKind.Guest)
                window.computer.pickGuestIcon(id)
            else
                window.computer.pickNoProfileIcon(id)
            return window.computer.iconProblem
        }
        guestColor: window.computer.guestColor
        noProfileColor: window.computer.noProfileColor
        pickModeColor: (kind, id) => {
            if (kind === Theme.WindowKind.Guest)
                window.computer.pickGuestColor(id)
            else
                window.computer.pickNoProfileColor(id)
            return window.computer.colorProblem
        }
        // Only where the keyboard is.
        alternatePlace: otherPlace.held && window.active
        backLabel: qsTr("Back to %1").arg(window.view?.title || (shell.withProfiles ? window.controller.handle
                   : shell.kind === Theme.WindowKind.Guest ? qsTr("Guest") : qsTr("No profile")))
        popupNotice: window.settings?.popupNotice ?? true
        places: Component {
            PlacePages {
                records: window.records
                settings: window.settings
                computer: window.computer
                profiles: window.controller
                downloadName: window.savingNames
                ofProfile: shell.withProfiles
                place: shell.place
                handle: shell.withProfiles && !shell.locked ? window.controller.handle : ""
                onPickerRequested: shell.pickIcon()
                onColorPickerRequested: shell.pickColor()
                onAskingChanged: window.placeAsks = asking
            }
        }
        // Not a page behind the settings.
        Keys.onEscapePressed: if (!shell.placeShown)
            window.currentOwner?.stop()

        // The page for a new profile, or the welcome page, takes the place of a lock page.
        onCoveredChanged: if (covered)
            window.entries.forgetLinks()
        onNoProfileChosen: window.entries.selectNoProfile()
        onGuestChosen: window.entries.selectGuest()
        onProfileChosen: (handle) => window.entries.selectProfile(window.controller.idOf(handle))
        onProfileCreated: (id, wanted) => {
            if (wanted)
                window.entries.selectProfile(id)
            else
                window.entries.openProfile(id)
        }
        connectorLines: window.settings?.connectorLines ?? window.connectorLines
        onConnectorLinesRequested: (shown) => window.setConnectorLines(shown)
        onProfileCloseRequested: window.closing.closeEntry(window.entries.selectedEntry)
        onLockAllRequested: window.closing.lockAll()
        onNewWindowRequested: window.newWindowRequested()
        onQuitRequested: window.closing.quit()
        onPictureRequested: pictureChooser.open()
        onReplacementRequested: pictureChooser.replace()

        BrowsingView {
            id: presentation

            surface: shell
            owner: window.currentOwner
            hasRecords: window.records !== null
            hasSettings: !shell.withProfiles || (window.settings?.available ?? false)
            onLinkWindowRequested: (address) =>
                window.linkWindowRequested(window.entries.kind, window.entries.profile, address)
            onLinkPlaceRequested: (address, kind, name, inNewWindow) =>
                window.openLinkIn(address, kind, name, inNewWindow)
        }
        Repeater {
            id: owners

            model: window.entries

            EntryTabs {
                id: owner

                required property var model

                anchors.fill: parent
                entryId: model.entryId
                context: model.context
                records: window.holders.recordsOf(model.entryId)
                settings: window.holders.settingsOf(model.profileId)
                computer: window.computer
                Component.onCompleted: window.holders.watchDownloads(entryId, downloads)
                onClosingAsked: (inPage) => window.showQuestion(entryId, inPage)
                onPagesReady: (round) => window.closing.pagesReady(entryId, round)
                onDownloadsReady: (round) => window.closing.downloadsReady(entryId, round)
                onStayed: (round) => window.closing.refused(entryId, round)
                onPlacesAsked: (places) => window.offerPlaces(places, model.profileId)
                onPlaceChosen: (kind, name, address) =>
                    window.openInOffered(address, kind, name, owner)
            }
        }
    }
}
