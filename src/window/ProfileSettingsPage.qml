// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui

SettingsPage {
    required property ProfileSettingsEditor controller

    lockChoices: controller?.lockChoices ?? []
    lockMinutes: controller?.lockMinutes ?? 15
    lockWithComputer: controller?.lockWithComputer ?? true
    showPopupNotice: controller?.popupNotice ?? true
    lockProblem: controller?.lockProblem ?? ""
    popupProblem: controller?.popupProblem ?? ""
    showSource: controller?.showSource ?? true
    sourceProblem: controller?.sourceProblem ?? ""
    enabled: controller?.available ?? false
    groups: []
    onLockMinutesRequested: (minutes) => { if (controller) controller.setLockMinutes(minutes) }
    onLockWithComputerRequested: (on) => { if (controller) controller.setLockWithComputer(on) }
    onSourceRequested: (shown) => { if (controller) controller.setShowSource(shown) }
    onPopupNoticeRequested: (on) => { if (controller) controller.setPopupNotice(on) }
}
