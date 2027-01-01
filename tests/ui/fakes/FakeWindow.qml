// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Wakaba.Fakes
import Wakaba.Ui

// The window view with fake data, set up like one of the frames of the approved
// look: 1 to 6 for round 3, 11 to 18 for round 5. The profile personal is locked;
// its password is "meow".
WindowView {
    id: window

    property int frame: 1
    property bool personalLocked: true

    readonly property bool round5: frame > 10
    readonly property bool withoutProfile: frame === 5 || frame === 6
    readonly property string pageName: ({ 5: "night-sky", 6: "", 14: "not-an-address",
                                          15: "no-such-place", 16: "stopped",
                                          18: "" })[frame] ?? "volcanoes"
    readonly property FakeSourceModel source: FakeSourceModel {
        page: window.pageName
    }
    readonly property FakeStyleModel styles: FakeStyleModel {
        page: window.pageName
        nodeId: window.pointedNode
        onInlineStyleChanged: (nodeId, style) => {
            window.source.setInlineStyle(nodeId, style)
            if (nodeId === 3) {
                fakePage.headingSize = data(index(0, 0), Qt.UserRole + 4)
                fakePage.headingColor = data(index(1, 0), Qt.UserRole + 6)
            }
        }
    }
    readonly property var glyphs: frame === 5 ? ["moon", "globe"] : frame === 6 ? ["book"]
                                : [pageName === "volcanoes" ? "mountain" : "book",
                                   "globe", "book", "globe"]

    // The first visible item of a type.
    function find(type: var, within: Item): Item {
        for (const child of within.children) {
            const found = !child.visible ? null : child instanceof type ? child : find(type, child)
            if (found)
                return found
        }
        return null
    }

    // One of the screens of the fourth round in place of the page: records, forget,
    // forget-all, settings, global or global-example.
    property string screen
    readonly property FakeRecords recordsPage: FakeRecords {
        anchors.fill: parent
        visible: window.place === PlaceButtons.Place.Records
    }
    readonly property FakeSettings settingsPage: FakeSettings {
        anchors.fill: parent
        visible: window.place === PlaceButtons.Place.Settings && !window.picking && !window.pickingColor
        onPickerRequested: window.picking = true
        onColorPickerRequested: window.pickingColor = true
        handle: window.profileLocked || !window.withProfiles ? "" : window.selectedProfile
        picture: window.profilePicture
        showSource: !window.sourceClosed
        onSourceRequested: (shown) => window.sourceClosed = !shown
    }

    // Puts the keyboard focus and the values where the frame has them.
    function settle() {
        if (screen === "menu") {
            toggleMenu()
        } else if (screen === "picker") {
            place = PlaceButtons.Place.Settings
            picking = true
        } else if (["records", "forget", "forget-all"].includes(screen)) {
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
        else if (frame === 11) {
            styles.setColor(1, "#ac3653")
            const rows = find(StylesView, window) as StylesView
            const color = [...find(StyleRow, rows).parent.children].find(
                              (row) => (row as StyleRow)?.name === "color")
            rows.mix(color as StyleRow, 1, Qt.OtherFocusReason)
        } else if (frame === 14 || frame === 15 || frame === 18)
            focusAddress(Qt.TabFocusReason)
    }

    onPersonalLockedChanged: profileList.setProperty(1, "locked", personalLocked)

    function examplePicture(handle: string): url {
        const icons = { school: "open-book", personal: "game-controller", general: "brown-bear" }
        return ProfileIcons.picture(icons[handle], 128)
    }

    kind: !withoutProfile ? Theme.WindowKind.Profiles
        : frame === 5 ? Theme.WindowKind.NoProfile : Theme.WindowKind.Guest
    profiles: ListModel {
        id: profileList

        function add(handle: string, locked: bool) {
            append({ handle: handle, locked: locked,
                     lockProgress: ProfileButton.LockProgress.Done,
                     picture: String(window.examplePicture(handle)) })
        }
        Component.onCompleted: {
            add("school", false)
            add("personal", window.personalLocked)
            add("general", false)
        }
    }
    selectedProfile: frame === 4 ? "personal" : "school"
    profileLocked: selectedProfile === "personal" && personalLocked
    profilePicture: examplePicture(selectedProfile)
    lockReason: "Locked after 15 minutes without use"
    tabs: !withoutProfile ? volcanoTabs : frame === 5 ? moonTabs : newTab
    activeTab: 1
    tabGlyphOf: (tabId) => glyphs[tabId - 1] ?? "globe"
    address: ({ 5: "https://skyclub.example/night-sky", 6: "", 14: "how do volcanoes work",
                15: "volcanos.exampel", 18: "" })[frame]
             ?? "https://fieldbook.example/earth/volcanoes"
    canGoBack: frame !== 6
    canGoForward: false
    explained: frame === 5
    popupBlocked: frame === 5
    hasPage: pageName !== ""
    darkPage: fakePage.dark
    ownPage: ["not-an-address", "no-such-place", "stopped"].includes(pageName)
    sourceClosed: frame === 12
    glimpse: "<h1>How volcanoes form</h1>"
    pointedNode: ({ 3: 4, 6: 0, 14: 5, 18: 0 })[frame] ?? 3
    pointedBox: fakePage.boxOf(pointedNode)
    sourceModel: source
    stylesModel: styles

    property bool picking: false
    property bool pickingColor: false
    onPlaceChanged: if (place !== PlaceButtons.Place.Settings) {
        picking = false
        pickingColor = false
    }
    readonly property Loader colorPicker: Loader {
        anchors.fill: parent
        active: window.pickingColor
        focus: active
        sourceComponent: ColorPicker {
            handle: window.settingsPage.handle
            kind: window.kind
            profilePicture: window.profilePicture
            guestIcon: window.guestIcon
            noProfileIcon: window.noProfileIcon
            profileColor: window.profileColor
            guestColor: window.guestColor
            noProfileColor: window.noProfileColor
            onCloseRequested: window.pickingColor = false
            onPicked: (kind, id) => {
                if (kind === Theme.WindowKind.Guest)
                    window.guestColor = id
                else if (kind === Theme.WindowKind.NoProfile)
                    window.noProfileColor = id
                else
                    window.profileColor = id
                window.pickingColor = false
            }
        }
    }
    readonly property Loader picker: Loader {
        anchors.fill: parent
        active: window.picking
        focus: active
        sourceComponent: IconPicker {
            handle: "school"
            profileIcon: "open-book"
            onCloseRequested: window.picking = false
            onPicked: window.picking = false
        }
    }
    placeItem: [recordsPage, settingsPage, picker, colorPicker]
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
    onAboutRequested: (byKeyboard) => about.show(byKeyboard)
    onPopupDismissed: popupBlocked = false
    onPointed: (nodeId) => pointedNode = nodeId

    FakeBackend {
        id: backend
    }

    AboutCard {
        id: about

        facts: [{ name: "Version", value: "Not released yet" }, { name: "Commit", value: "9ec46c4" }]
        licenses: [{ name: "Wakaba", license: "GPL-3.0-or-later" }]
        licenseTextOf: () => "A long text. ".repeat(900)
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

    strips: DownloadStrip {
        id: strip

        visible: window.frame === 17
        fileName: "volcano.pdf"
        folders: ["~/Downloads", "~/Documents", "~/Desktop"]
        size: 2000000
        width: parent?.width ?? 0
        onSaveRequested: (fileName, folder) => {
            path = folders[folder] + "/" + fileName
            progress = 0
            phase = DownloadStrip.Phase.Saving
        }
        onOtherFolderRequested: {
            folders = [...folders, "~/Pictures"]
            folder = folders.length - 1
        }
        onCancelRequested: visible = false
        onDismissed: visible = false

        // A download that takes a few seconds.
        Timer {
            interval: 180
            repeat: true
            running: strip.saving
            onTriggered: {
                strip.progress += 0.05
                if (strip.progress >= 1)
                    strip.phase = DownloadStrip.Phase.Saved
            }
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

        Component.onCompleted: setProperty(0, "title", ({ 14: "Not an address",
                                                         15: "No such place", 16: "Page stopped",
                                                         18: "New tab" })[window.frame]
                                                      ?? "Volcanoes")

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
