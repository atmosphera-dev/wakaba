// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui

// The settings page with fake data. The groups are the example of the approved look,
// in which a parent has locked the camera.
SettingsPage {
    id: page

    property bool microphone: true
    readonly property var example: [{
        section: "Example",
        glyph: "camera",
        title: "Video calls",
        text: "Example only. These settings are not in Wakaba yet.",
        settings: [
            { key: "microphone", title: "Microphone", glyph: "microphone",
              text: "Let sites ask to use the microphone.", on: microphone,
              source: SettingSwitch.Source.Stored },
            { key: "camera", title: "Camera", glyph: "camera",
              text: "Let sites ask to use the camera.", on: false,
              source: SettingSwitch.Source.Parent,
              reason: "We use this computer in the living room. People in the background might be on camera." }
        ]
    }]

    handle: "school"
    profileId: "school-id"
    sitesSummary: "Any site can open in school."
    lockChoices: [1, 2, 5, 10, 15, 30, 60, 120, 240, 480, 0]
    onLockMinutesRequested: (minutes) => lockMinutes = minutes
    onLockWithComputerRequested: (on) => lockWithComputer = on
    onPopupNoticeRequested: (on) => showPopupNotice = on
    onGlobalSettingRequested: (key, on) => microphone = on
}
