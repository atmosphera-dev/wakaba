// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Wakaba.Ui

import "LockReasons.js" as LockReasons

// The window of the password profiles, connected to them: first start, a new profile,
// locking, unlocking and the settings. Tabs, pages and site records come from whoever
// uses it, as with WindowView.
WindowView {
    id: window

    required property ProfilesController controller
    // Whether the form for a new profile is shown.
    property bool creating: false
    // The application supplies its exact-unlock places. Standalone previews
    // keep the controller-wired settings below.
    property Component places: Component {
        SettingsPage {
            visible: window.place === PlaceButtons.Place.Settings
            handle: window.profileLocked ? "" : window.selectedProfile
            showSource: !window.sourceClosed
            onPickerRequested: window.pickIcon()
            onSourceRequested: (shown) => window.sourceClosed = !shown
            lockChoices: window.controller.lockChoices
            lockMinutes: window.controller.lockMinutes
            lockWithComputer: window.controller.lockWithComputer
            showPopupNotice: window.controller.popupNotice
            onLockMinutesRequested: (minutes) => window.controller.setLockMinutes(minutes)
            onLockWithComputerRequested: (on) => window.controller.setLockWithComputer(on)
            onPopupNoticeRequested: (on) => window.controller.setPopupNotice(on)
        }
    }

    // The kid wants to choose a picture; controller.choosePicture() takes it.
    signal pictureRequested()
    signal replacementRequested()
    signal modeIconChosen(int kind, string iconId)
    property bool picking: false
    property string pictureProblem
    readonly property FocusKeeper previous: FocusKeeper {}

    function pickIcon() {
        if (profileLocked || place !== PlaceButtons.Place.Settings)
            return
        previous.note(window)
        pictureProblem = ""
        picking = true
    }
    function finishPick(saved: bool) {
        if (saved) {
            picking = false
            previous.giveBack()
        } else {
            pictureProblem = qsTr("Wakaba couldn't save this picture.")
        }
    }
    function replacePicture(file: url) {
        if (picking)
            finishPick(controller.replacePicture(file))
    }
    onPlaceChanged: if (place !== PlaceButtons.Place.Settings) picking = false
    onSelectedProfileChanged: picking = false
    onCoveredChanged: picking = false

    kind: Theme.WindowKind.Profiles
    profiles: controller.profiles
    canLockAll: controller.canLockAll
    selectedProfile: controller.handle
    profilePicture: Theme.profileImage(controller.iconId, controller.picture, 128)
    profileLocked: controller.locked
    lockProgress: controller.lockProgress
    changesLost: controller.changesLost
    lockReason: LockReasons.reasonText(controller.lockReason, controller.idleMinutes)
    unlockAttempt: controller.unlockAttempt
    popupNotice: controller.popupNotice
    covered: creating || !controller.hasProfiles

    onProfileChosen: (handle) => {
        controller.select(handle)
        place = PlaceButtons.Place.None
    }
    onUnlockRequested: (password) => controller.unlock(password)
    onLockRequested: controller.lock()
    // This adapter owns the only profiles window, so closing is always the last close.
    onProfileCloseRequested: controller.lock()
    onLockAllRequested: controller.lockAll()
    onAddProfileRequested: creating = true
    onRecordsRequested: place = PlaceButtons.Place.Records
    onSettingsRequested: place = PlaceButtons.Place.Settings
    onPlaceLeft: place = PlaceButtons.Place.None
    // The page to unlock it, and not the settings, says what happened.
    onProfileLockedChanged: if (profileLocked)
        place = PlaceButtons.Place.None

    Connections {
        target: window.controller

        function onCreated() {
            window.creating = false
            window.place = PlaceButtons.Place.None
        }
    }

    cover: SetupView {
        anchors.fill: parent
        focus: window.covered
        hasProfiles: window.controller.hasProfiles
        creating: window.creating
        handleProblem: window.controller.handleProblem(handle)
        iconId: window.controller.newIconId
        picture: Theme.profileImage(iconId, window.controller.newPicture, 48)
        onIconChosen: (id) => window.controller.chooseIcon(id)
        pictureProblem: window.controller.newPictureProblem
        attempt: window.controller.createAttempt
        onStarted: window.creating = true
        onCanceled: {
            window.creating = false
            window.controller.forgetNewProfile()
        }
        onPictureRequested: window.pictureRequested()
        onCreateRequested: (handle, password) => window.controller.create(handle, password)
        onGuestWindowRequested: window.guestWindowRequested()
        onNoProfileWindowRequested: window.noProfileWindowRequested()
    }
    placeItem: Item {
        anchors.fill: parent
        Loader {
            anchors.fill: parent
            visible: !window.picking
            sourceComponent: window.places
        }
        Loader {
            anchors.fill: parent
            active: window.picking
            focus: active
            sourceComponent: IconPicker {
                handle: window.selectedProfile
                profileIcon: window.controller.iconId
                profilePicture: window.controller.picture
                problem: window.pictureProblem
                onCloseRequested: window.finishPick(true)
                onPictureRequested: window.replacementRequested()
                onPicked: (kind, id) => {
                    if (kind === Theme.WindowKind.Profiles) {
                        window.finishPick(window.controller.setIcon(id))
                    } else {
                        window.modeIconChosen(kind, id)
                        window.finishPick(true)
                    }
                }
            }
        }
    }
}
