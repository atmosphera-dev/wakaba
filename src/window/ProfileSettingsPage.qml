// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui

SettingsPage {
    id: page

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
    siteLists: SiteSettings {
        handle: page.handle
        allowed: page.controller?.allowedSites ?? []
        blocked: page.controller?.blockedSites ?? []
        summary: page.controller?.sitesSentence(page.handle, allowed, blocked) ?? ""
        problem: page.controller?.sitesProblem ?? ""
        removedSite: page.controller?.removedSite ?? ""
        removedFromAllowed: page.controller?.removedFromAllowed ?? false
        // For another answer when the lists have changed.
        preview: {
            void allowed.length
            void blocked.length
            return (text, allowing) => page.controller?.previewSite(text, allowing) ?? {}
        }
        add: (text, allowing) => page.controller?.addSite(text, allowing) ?? false
        onRemoveRequested: (site, allowing) => page.controller?.removeSite(site, allowing)
        onUndoRequested: page.controller?.putBackSite()
    }
    onLockMinutesRequested: (minutes) => { if (controller) controller.setLockMinutes(minutes) }
    onLockWithComputerRequested: (on) => { if (controller) controller.setLockWithComputer(on) }
    onSourceRequested: (shown) => { if (controller) controller.setShowSource(shown) }
    onPopupNoticeRequested: (on) => { if (controller) controller.setPopupNotice(on) }
}
