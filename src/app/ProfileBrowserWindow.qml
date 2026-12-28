// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Wakaba.Engine
import Wakaba.Window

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

    signal guestWindowRequested()
    signal noProfileWindowRequested()
    signal quitRequested()
    signal pictureRequested()
    signal closeRequested()
    signal closingAsked()
    signal stayed()

    function showSelectedOwner() {
        currentOwner = owners.itemAt(browsing.selectedRow) as ProfileTabs
    }
    function ownerRemoved(removed: Item) {
        if (removed === currentOwner)
            currentOwner = null
    }

    width: 1440
    height: 900
    minimumWidth: 900
    minimumHeight: 560
    visible: true
    title: !view || view.title === "" ? "Wakaba" : qsTr("%1 - Wakaba").arg(view.title)
    Component.onCompleted: showSelectedOwner()
    onPictureRequested: pictureChooser.open()

    ProfilePictureChooser {
        id: pictureChooser

        controller: window.controller
    }
    Connections {
        target: window.browsing

        function onSelectionChanged() { window.showSelectedOwner() }
    }
    ProfilesWindow {
        id: profileSurface

        anchors.fill: parent
        focus: true
        controller: window.controller
        Keys.onEscapePressed: window.currentOwner?.stop()
        onGuestWindowRequested: window.guestWindowRequested()
        onNoProfileWindowRequested: window.noProfileWindowRequested()
        onQuitRequested: window.quitRequested()
        onPictureRequested: window.pictureRequested()

        BrowsingView {
            surface: profileSurface
            owner: window.currentOwner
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
                onCloseWanted: window.closeRequested()
                onClosingAsked: window.closingAsked()
                onStayed: window.stayed()
            }
        }
    }
}
