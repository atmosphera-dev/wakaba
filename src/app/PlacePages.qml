// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui
import Wakaba.Window

// The site records and the settings of what is selected: those of an unlocked profile, or
// for Guest and No profile the settings of the computer.
Item {
    id: places

    // Of the unlock. Null for Guest and No profile.
    required property SiteRecordsModel records
    required property ProfileSettingsEditor settings
    required property ComputerSettings computer
    required property ProfilesController profiles
    required property string downloadName
    required property bool ofProfile
    required property int place
    required property string handle
    // Whether the kid is asked something here, or fills it in.
    readonly property bool asking: siteRecords.visible
                                   && siteRecords.question !== SiteRecordsPage.Question.None
                                   || profileSettings.visible && profileSettings.managing
    signal pickerRequested()
    signal colorPickerRequested()

    ProfileRecordsPage {
        id: siteRecords

        anchors.fill: parent
        visible: places.place === PlaceButtons.Place.Records
        controller: places.records
        handle: places.handle
    }
    ProfileSettingsPage {
        id: profileSettings

        anchors.fill: parent
        profiles: places.profiles
        downloadName: places.downloadName
        visible: places.place === PlaceButtons.Place.Settings && places.ofProfile
        controller: places.settings
        onPickerRequested: places.pickerRequested()
        onColorPickerRequested: places.colorPickerRequested()
        handle: places.handle
    }
    SettingsPage {
        anchors.fill: parent
        visible: places.place === PlaceButtons.Place.Settings && !places.ofProfile
        showSource: places.computer.showSource
        sourceProblem: places.computer.sourceProblem
        onPickerRequested: places.pickerRequested()
        onColorPickerRequested: places.colorPickerRequested()
        onSourceRequested: (shown) => places.computer.setShowSource(shown)
    }
}
