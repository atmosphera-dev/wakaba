// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Wakaba.Ui

import "LockReasons.js" as LockReasons

// The view of a window, connected to the password profiles: the welcome page, a new profile,
// unlocking, the settings and the icons. What is open, tabs and pages come from whoever uses
// it, as with WindowView.
WindowView {
    id: window

    required property ProfilesController controller
    // Whether the form for a new profile is shown.
    property bool creating: false
    // Whether the welcome page is, unless there is that form.
    property bool welcoming: false
    // The application supplies its exact-unlock places. Standalone previews
    // keep the controller-wired settings below.
    property Component places: Component {
        SettingsPage {
            visible: window.place === PlaceButtons.Place.Settings
            handle: window.locked || !window.withProfiles ? "" : window.selectedProfile
            showSource: !window.sourceClosed
            onPickerRequested: window.pickIcon()
            onColorPickerRequested: window.pickColor()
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
    // There is a new profile, and whether the kid still waits for it.
    signal profileCreated(var id, bool wanted)

    // Store an icon or a color for Guest or No profile, and return what went wrong.
    property var pickModeIcon: (kind, id) => ""
    property var pickModeColor: (kind, id) => ""
    // An icon or a picture is picked, or a color. Never both.
    property bool picking: false
    property bool pickingColor: false
    property string pictureProblem
    readonly property FocusKeeper previous: FocusKeeper {}

    function pickIcon() {
        openPicker(false)
    }
    function pickColor() {
        openPicker(true)
    }
    function openPicker(forColor: bool) {
        if (locked || place !== PlaceButtons.Place.Settings)
            return
        previous.note(window)
        pictureProblem = ""
        picking = !forColor
        pickingColor = forColor
    }
    function closePickers() {
        picking = false
        pickingColor = false
    }
    function finishPick(problem: string) {
        pictureProblem = problem
        if (problem === "") {
            closePickers()
            previous.giveBack()
        }
    }
    function pickedText(saved: bool): string {
        return saved ? "" : qsTr("Wakaba couldn't save this picture.")
    }
    function pickedColorText(saved: bool): string {
        return saved ? "" : qsTr("Wakaba couldn't save this color.")
    }
    function replacePicture(file: url) {
        if (picking)
            finishPick(pickedText(controller.replacePicture(file)))
    }
    // Something of the bar was chosen: that is what the kid wants to see now.
    function leavePages() {
        welcoming = false
        stopCreating()
        place = PlaceButtons.Place.None
    }
    function stopCreating() {
        creating = false
        controller.forgetNewProfile()
    }
    onPlaceChanged: if (place !== PlaceButtons.Place.Settings) closePickers()
    onKindChanged: closePickers()
    onSelectedProfileChanged: closePickers()
    onCoveredChanged: closePickers()

    kind: Theme.WindowKind.Profiles
    profiles: controller.profiles
    canLockAll: controller.canLockAll
    selectedProfile: controller.handle
    profilePicture: Theme.profileImage(controller.iconId, controller.picture, 128)
    profileColor: controller.colorId
    profileLocked: controller.locked
    lockProgress: controller.lockProgress
    changesLost: controller.changesLost
    profileId: controller.profileId
    managementBusy: controller.removing
    managementProblem: controller.managementProblem
    halfDeleted: controller.halfDeleted
    passwordResult: controller.lockedPasswordResult
    lockReason: LockReasons.reasonText(controller.lockReason, controller.idleMinutes)
    unlockAttempt: controller.unlockAttempt
    popupNotice: controller.popupNotice
    covered: creating || welcoming

    onProfileChosen: leavePages()
    onGuestChosen: leavePages()
    onNoProfileChosen: leavePages()
    onUnlockRequested: (password) => controller.unlock(password)
    onLockRequested: controller.lock()
    onDeleteRequested: (id, handle) => controller.remove(id, handle)
    onManagementCanceled: controller.forgetManagementProblem()
    onAddProfileRequested: creating = true
    onRecordsRequested: place = PlaceButtons.Place.Records
    onSettingsRequested: place = PlaceButtons.Place.Settings
    onPlaceLeft: place = PlaceButtons.Place.None
    // The page to unlock it, and not the settings, says what happened.
    onLockedChanged: if (locked)
        place = PlaceButtons.Place.None

    Connections {
        target: window.controller

        function onCreated(id: var) {
            const wanted = window.creating
            if (wanted)
                window.leavePages()
            window.profileCreated(id, wanted)
        }
    }

    cover: SetupView {
        anchors.fill: parent
        focus: window.covered
        hasProfiles: window.controller.hasProfiles
        creating: window.creating
        guestIcon: window.guestIcon
        noProfileIcon: window.noProfileIcon
        handleProblem: window.controller.handleProblem(handle)
        iconId: window.controller.newIconId
        picture: Theme.profileImage(iconId, window.controller.newPicture, 48)
        onIconChosen: (id) => window.controller.chooseIcon(id)
        colorId: window.controller.newColorId
        onColorChosen: (id) => window.controller.chooseColor(id)
        pictureProblem: window.controller.newPictureProblem
        attempt: window.controller.createAttempt
        onStarted: window.creating = true
        onCanceled: window.stopCreating()
        onPictureRequested: window.pictureRequested()
        onCreateRequested: (handle, password) => window.controller.create(handle, password)
        onGuestChosen: window.guestChosen()
        onNoProfileChosen: window.noProfileChosen()
    }
    placeItem: Item {
        anchors.fill: parent
        Loader {
            anchors.fill: parent
            visible: !window.picking && !window.pickingColor
            sourceComponent: window.places
        }
        Loader {
            anchors.fill: parent
            active: window.picking
            focus: active
            sourceComponent: IconPicker {
                handle: window.withProfiles ? window.selectedProfile : ""
                kind: window.kind
                profileIcon: window.controller.iconId
                profilePicture: window.controller.picture
                guestIcon: window.guestIcon
                noProfileIcon: window.noProfileIcon
                problem: window.pictureProblem
                onTargetChosen: window.pictureProblem = ""
                onCloseRequested: window.finishPick("")
                onPictureRequested: window.replacementRequested()
                onPicked: (kind, id) => window.finishPick(kind === Theme.WindowKind.Profiles
                        ? window.pickedText(window.controller.setIcon(id))
                        : window.pickModeIcon(kind, id))
            }
        }
        Loader {
            anchors.fill: parent
            active: window.pickingColor
            focus: active
            sourceComponent: ColorPicker {
                handle: window.withProfiles ? window.selectedProfile : ""
                kind: window.kind
                profileIcon: window.controller.iconId
                profilePicture: window.controller.picture
                guestIcon: window.guestIcon
                noProfileIcon: window.noProfileIcon
                profileColor: window.profileColor
                guestColor: window.guestColor
                noProfileColor: window.noProfileColor
                problem: window.pictureProblem
                onTargetChosen: window.pictureProblem = ""
                onCloseRequested: window.finishPick("")
                onPicked: (kind, id) => window.finishPick(kind === Theme.WindowKind.Profiles
                        ? window.pickedColorText(window.controller.setColor(id))
                        : window.pickModeColor(kind, id))
            }
        }
    }
}
