// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Engine
import Wakaba.Ui

// A no-profile or guest window. The browsing owner has the same lifetime.
Window {
    id: window

    required property BrowsingContext context
    property bool guest: false
    property url address
    property url otherAddress
    property alias strips: windowView.strips
    property alias downloads: browsing.downloads
    readonly property alias current: browsing.current
    readonly property alias view: browsing.view
    readonly property alias livePage: browsing.livePage
    readonly property alias target: browsing.target
    property alias goingToSource: browsing.goingToSource
    property alias preparingQuit: browsing.preparingQuit
    property bool managedClosing: false

    signal noProfileWindowRequested()
    signal guestWindowRequested()
    signal profilesWindowRequested()
    signal quitRequested()
    signal closingAsked()
    signal stayed()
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
        browsing.resetClose()
    }

    width: 1440
    height: 900
    minimumWidth: 480
    minimumHeight: 320
    visible: true
    title: !view || view.title === "" ? "Wakaba" : qsTr("%1 - Wakaba").arg(view.title)

    onAddressChanged: browsing.open(address, otherAddress)
    onClosing: (close) => {
        if (managedClosing && !preparingQuit && !browsing.agreed) {
            close.accepted = false
            closeRequested()
            return
        }
        if (!browsing.agreed)
            browsing.askToClose()
        close.accepted = browsing.agreed && !preparingQuit
    }
    Component.onCompleted: {
        if (address.toString() !== "")
            browsing.open(address, otherAddress)
    }

    WindowView {
        id: windowView

        anchors.fill: parent
        focus: true
        kind: window.guest ? Theme.WindowKind.Guest : Theme.WindowKind.NoProfile
        Keys.onEscapePressed: browsing.stop()
        onNewWindowRequested: window.guest ? window.guestWindowRequested() : window.noProfileWindowRequested()
        onGuestWindowRequested: window.guestWindowRequested()
        onNoProfileWindowRequested: window.noProfileWindowRequested()
        onProfilesWindowRequested: window.profilesWindowRequested()
        onQuitRequested: window.quitRequested()

        BrowsingView {
            surface: windowView
            owner: browsing
        }
        BrowsingOwner {
            id: browsing

            anchors.fill: parent
            context: window.context
            tabs.keepLastTab: false
            onCloseWanted: window.close()
            onCloseReady: window.closeReady()
            onClosingAsked: window.closingAsked()
            onStayed: window.stayed()
        }
    }
}
