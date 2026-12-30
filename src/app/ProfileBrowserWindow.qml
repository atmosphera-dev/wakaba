// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Wakaba.Engine
import Wakaba.Window
import Wakaba.Ui

// One shared profiles surface, with one live owner per unlocked generation.
Window {
    id: window

    required property ProfilesController controller
    required property ProfileBrowsers browsing
    property ProfileTabs currentOwner: null
    readonly property PageView view: currentOwner?.view ?? null
    readonly property LivePage livePage: currentOwner?.livePage ?? null
    readonly property WindowTabs tabs: currentOwner?.tabs ?? null
    readonly property DownloadList downloads: currentOwner?.downloads ?? null
    property bool managedClosing: false
    property bool pendingClose: false
    property bool mayClose: false
    property bool finishingClose: false

    signal guestWindowRequested()
    signal noProfileWindowRequested()
    signal quitRequested()
    signal pictureRequested()
    signal closeRequested()
    signal closingAsked()
    signal stayed()
    signal closeReady()

    function showSelectedOwner() {
        currentOwner = owners.itemAt(browsing.selectedRow) as ProfileTabs
    }
    function ownerRemoved(removed: Item) {
        if (removed === currentOwner)
            currentOwner = null
    }
    function ownerFor(id: string, generation: string): ProfileTabs {
        for (let row = 0; row < owners.count; ++row) {
            const owner = owners.itemAt(row) as ProfileTabs
            if (owner?.profileId === id && owner.generation === generation)
                return owner
        }
        return null
    }
    function retireOwner(id: string, generation: string) {
        const owner = ownerFor(id, generation)
        if (!owner)
            return
        presentation.retireOwner(owner)
        if (currentOwner === owner)
            currentOwner = null
        owner.retire()
    }
    function prepareClose() {
        pendingClose = true
        if (finishingClose) {
            if (browsing.closing.phase === ProfileClosing.Unfinished)
                closingStatus.open()
            return
        }
        if (browsing.closing.phase === ProfileClosing.Idle)
            browsing.prepareClose()
        else if (browsing.closing.closeWhenFinished()) {
            if (managedClosing)
                closeReady()
            else
                finishClose()
        }
    }
    function finishClose() {
        finishingClose = true
        if (browsing.closing.phase === ProfileClosing.Idle) {
            closeWhenAllAreLocked()
            return
        }
        browsing.closing.commit()
        if (browsing.closing.phase === ProfileClosing.Unfinished)
            closingStatus.open()
    }
    // A profile can be unlocked while others are being locked, or was not part of that. It is
    // asked and locked as well before the window goes.
    function closeWhenAllAreLocked() {
        if (browsing.hasOpenProfiles()) {
            browsing.prepareClose()
            return
        }
        mayClose = true
        close()
    }
    function resetClose() {
        pendingClose = false
        finishingClose = false
        browsing.closing.cancel()
    }
    function finishLocking() {
        if (browsing.closing.closingWindow) {
            if (finishingClose) {
                closingStatus.close()
                closeWhenAllAreLocked()
            }
        } else if (pendingClose) {
            browsing.prepareClose()
        }
    }

    width: 1440
    height: 900
    minimumWidth: 480
    minimumHeight: 320
    visible: true
    title: !view || view.title === "" ? "Wakaba" : qsTr("%1 - Wakaba").arg(view.title)
    Component.onCompleted: showSelectedOwner()
    onPictureRequested: pictureChooser.open()
    onClosing: (event) => {
        event.accepted = mayClose
        if (!mayClose) {
            if (managedClosing)
                closeRequested()
            else
                prepareClose()
        }
    }

    ProfilePictureChooser {
        id: pictureChooser

        controller: window.controller
    }
    Connections {
        target: window.browsing

        function onSelectionChanged() { window.showSelectedOwner() }
        function onRetiring(id: string, generation: string) { window.retireOwner(id, generation) }
    }
    Connections {
        target: window.browsing.closing

        function onPagesRequested(id: string, generation: string, round: string) {
            const owner = window.ownerFor(id, generation)
            if (owner) {
                window.controller.selectIdForClosing(id)
                owner.askPages(round)
            } else {
                window.browsing.closing.pagesReady(id, generation, round)
            }
        }
        function onDownloadsRequested(id: string, generation: string, round: string) {
            const owner = window.ownerFor(id, generation)
            if (owner) {
                window.controller.selectIdForClosing(id)
                owner.askDownloads(round)
            } else {
                window.browsing.closing.downloadsReady(id, generation, round)
            }
        }
        function onResetRequested(id: string, generation: string) {
            window.ownerFor(id, generation)?.resetClose()
        }
        function onPrepared() {
            if (window.browsing.closing.closingWindow) {
                if (window.managedClosing && !window.finishingClose)
                    window.closeReady()
                else
                    window.finishClose()
            }
        }
        function onStayed() {
            window.pendingClose = false
            window.finishingClose = false
            window.stayed()
        }
        function onFinished() { window.finishLocking() }
        function onUnfinished() {
            if (window.finishingClose)
                closingStatus.open()
        }
        function onAbandoned() {
            closingStatus.close()
            window.mayClose = true
            window.close()
        }
    }
    // Uses the existing window-close card. The status text is proposed copy.
    T.Popup {
        id: closingStatus

        parent: T.Overlay.overlay
        width: parent?.width ?? 0
        height: parent?.height ?? 0
        modal: true
        focus: true
        closePolicy: T.Popup.NoAutoClose
        onOpened: {
            window.closingAsked()
            unfinishedCard.takeFocus()
        }
        contentItem: QuestionCard {
            id: unfinishedCard

            objectName: "unfinishedProfileLock"
            kind: closingStatus.visible ? QuestionCard.Kind.EndSaving : QuestionCard.Kind.None
            message: qsTr("Locking is not finished. You can close Wakaba anyway. The last changes may not be saved.")
            onAccepted: window.browsing.closing.abandon()
            onDismissed: closingStatus.close()
        }
    }
    ProfilesWindow {
        id: profileSurface

        anchors.fill: parent
        focus: true
        controller: window.controller
        backLabel: qsTr("Back to %1").arg(window.view?.title || window.controller.handle)
        popupNotice: window.currentOwner?.settings?.popupNotice ?? true
        places: Component {
            ProfilePlaces {
                records: window.currentOwner?.records ?? null
                settings: window.currentOwner?.settings ?? null
                place: profileSurface.place
                handle: window.controller.locked ? "" : window.controller.handle
                showSource: !profileSurface.sourceClosed
                onPickerRequested: profileSurface.pickIcon()
                onSourceRequested: (shown) => profileSurface.sourceClosed = !shown
            }
        }
        // Not a page behind the settings.
        Keys.onEscapePressed: if (!profileSurface.placeShown)
            window.currentOwner?.stop()
        onNewWindowRequested: window.noProfileWindowRequested()
        onGuestWindowRequested: window.guestWindowRequested()
        onNoProfileWindowRequested: window.noProfileWindowRequested()
        onQuitRequested: window.quitRequested()
        onPictureRequested: window.pictureRequested()
        onReplacementRequested: pictureChooser.replace()
        Connections {
            target: pictureChooser
            function onReplacementChosen(file: url) {
                profileSurface.replacePicture(file)
            }
        }

        BrowsingView {
            id: presentation
            surface: profileSurface
            owner: window.currentOwner
            hasRecords: !window.controller.locked && (window.currentOwner?.records ?? null) !== null
            hasSettings: !window.controller.locked && (window.currentOwner?.settings?.available ?? false)
        }
        Repeater {
            id: owners

            model: window.browsing
            onItemAdded: window.showSelectedOwner()
            onItemRemoved: (index, item) => window.ownerRemoved(item)

            ProfileTabs {
                required property var model

                anchors.fill: parent
                profileId: model.profileId
                generation: model.generation
                context: model.context
                records: model.records
                settings: model.settings
                onCloseWanted: window.closeRequested()
                onClosingAsked: window.closingAsked()
                onPagesReady: (round) => window.browsing.closing.pagesReady(profileId, generation,
                                                                         round)
                onCloseReady: (round) => window.browsing.closing.downloadsReady(profileId, generation,
                                                                             round)
                onStayed: (round) => window.browsing.closing.refused(profileId, generation, round)
            }
        }
    }
}
