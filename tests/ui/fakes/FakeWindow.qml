// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui

// The window view with fake data, set up like one of the frames of the approved
// look, 1 to 6. The profile personal is locked; its password is "meow".
WindowView {
    id: window

    property int frame: 1
    property bool personalLocked: true

    readonly property string pageName: frame === 6 ? "" : frame === 5 ? "night-sky" : "volcanoes"
    readonly property FakeSourceModel source: FakeSourceModel {
        page: window.pageName
    }
    readonly property FakeStyleModel styles: FakeStyleModel {
        page: window.pageName
        nodeId: window.pointedNode
        onInlineStyleChanged: (nodeId, style) => {
            window.source.setInlineStyle(nodeId, style)
            if (nodeId === 3)
                fakePage.headingSize = data(index(0, 0), Qt.UserRole + 4)
        }
    }
    readonly property var glyphs: frame < 5 ? ["mountain", "globe", "book", "globe"]
                                : frame === 5 ? ["moon", "globe"] : ["book"]

    // One of the screens of the fourth round in place of the page: records, forget,
    // forget-all, settings, global or global-example.
    property string screen
    readonly property FakeRecords recordsPage: FakeRecords {
        anchors.fill: parent
        visible: window.place === PlaceButtons.Place.Records
        closeLabel: window.backLabel
        onCloseRequested: window.placeLeft()
    }
    readonly property FakeSettings settingsPage: FakeSettings {
        anchors.fill: parent
        visible: window.place === PlaceButtons.Place.Settings
        handle: window.profileLocked ? "" : "school"
        closeLabel: window.backLabel
        onCloseRequested: window.placeLeft()
    }

    // Puts the keyboard focus and the values where the frame has them.
    function settle() {
        if (["records", "forget", "forget-all"].includes(screen)) {
            place = PlaceButtons.Place.Records
            recordsPage.choose("wikipedia.org")
            if (screen === "forget")
                recordsPage.ask("wikipedia.org")
            else if (screen === "forget-all")
                recordsPage.askAll()
        } else if (screen !== "") {
            place = PlaceButtons.Place.Settings
            if (screen !== "settings")
                settingsPage.scope = SettingsPage.Scope.Global
            if (screen === "global-example")
                settingsPage.groups = settingsPage.example
        } else if (frame === 2)
            styles.setNumber(0, 76)
        else if (frame === 5)
            focusMode(Qt.TabFocusReason)
        else if (frame === 6)
            focusAddress(Qt.TabFocusReason)
    }

    onPersonalLockedChanged: profileList.setProperty(1, "locked", personalLocked)

    kind: frame < 5 ? Theme.WindowKind.Profiles
        : frame === 5 ? Theme.WindowKind.NoProfile : Theme.WindowKind.Guest
    profiles: ListModel {
        id: profileList

        function add(handle: string, locked: bool) {
            append({ handle: handle, locked: locked,
                     picture: String(Qt.resolvedUrl("pictures/" + handle + ".svg")) })
        }
        Component.onCompleted: {
            add("school", false)
            add("personal", window.personalLocked)
            add("general", false)
        }
    }
    selectedProfile: frame === 4 ? "personal" : "school"
    profileLocked: selectedProfile === "personal" && personalLocked
    profilePicture: Qt.resolvedUrl("pictures/" + selectedProfile + ".svg")
    lockReason: "Locked after 15 minutes without use"
    tabs: frame < 5 ? volcanoTabs : frame === 5 ? moonTabs : newTab
    activeTab: 1
    tabGlyphOf: (tabId) => glyphs[tabId - 1] ?? "globe"
    address: frame < 5 ? "https://fieldbook.example/earth/volcanoes"
           : frame === 5 ? "https://skyclub.example/night-sky" : ""
    canGoBack: frame !== 6
    canGoForward: false
    explained: frame === 5
    popupBlocked: frame === 5
    hasPage: pageName !== ""
    darkPage: fakePage.dark
    pointedNode: frame === 3 ? 4 : frame === 6 ? 0 : 3
    pointedBox: fakePage.boxOf(pointedNode)
    sourceModel: source
    stylesModel: styles

    placeItem: [recordsPage, settingsPage]
    backLabel: profileLocked ? "Back to " + selectedProfile : "Back to Volcanoes"
    onRecordsRequested: place = PlaceButtons.Place.Records
    onSettingsRequested: place = PlaceButtons.Place.Settings
    onPlaceLeft: place = PlaceButtons.Place.None
    onProfileChosen: (handle) => {
        selectedProfile = handle
        unlockAttempt = LockPage.Attempt.Idle
    }
    onUnlockRequested: (password) => {
        unlockAttempt = LockPage.Attempt.Checking
        answer.right = backend.take(password) === "meow"
        answer.start()
    }
    onExplanationToggled: explained = !explained
    onPopupDismissed: popupBlocked = false
    onPointed: (nodeId) => pointedNode = nodeId

    FakeBackend {
        id: backend
    }

    // Checking a password takes a while.
    Timer {
        id: answer

        property bool right: false

        interval: 600
        onTriggered: {
            window.unlockAttempt = right ? LockPage.Attempt.Idle : LockPage.Attempt.Refused
            if (right)
                window.personalLocked = false
        }
    }

    FakePage {
        id: fakePage

        anchors.fill: parent
        name: window.pageName
        onPointed: (nodeId) => window.pointedNode = nodeId
    }

    ListModel {
        id: volcanoTabs

        ListElement { tabId: 1; title: "Volcanoes"; loading: false }
        ListElement { tabId: 2; title: "World atlas"; loading: false }
        ListElement { tabId: 3; title: "Rock types"; loading: false }
        ListElement { tabId: 4; title: "Loading"; loading: true }
    }
    ListModel {
        id: moonTabs

        ListElement { tabId: 1; title: "Night sky"; loading: false }
        ListElement { tabId: 2; title: "Moon phases"; loading: false }
    }
    ListModel {
        id: newTab

        ListElement { tabId: 1; title: "New tab"; loading: false }
    }
}
