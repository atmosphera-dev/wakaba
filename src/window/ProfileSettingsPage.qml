// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui

SettingsPage {
    required property ProfileSettingsEditor controller

    lockChoices: controller?.lockChoices ?? []
    lockMinutes: controller?.lockMinutes ?? 15
    showPopupNotice: controller?.popupNotice ?? true
    lockProblem: controller?.lockProblem ?? ""
    popupProblem: controller?.popupProblem ?? ""
    enabled: controller?.available ?? false
    showComputerLock: false
    groups: []
    onLockMinutesRequested: (minutes) => { if (controller) controller.setLockMinutes(minutes) }
    onPopupNoticeRequested: (on) => { if (controller) controller.setPopupNotice(on) }
}
