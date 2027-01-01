// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui

SiteRecordsPage {
    id: page
    required property SiteRecordsModel controller
    property SiteRecordsModel observedController: null

    records: controller
    progress: controller?.progress ?? ForgetQuestion.Progress.Idle
    forgettingSites: controller?.forgettingSites ?? []
    forgettingAll: controller?.forgettingAll ?? false
    problem: controller?.problem ?? ""
    loading: controller?.loading ?? false
    historyUnavailable: true
    onChosenSiteChanged: if (controller) controller.chosenSite = chosenSite
    onRowsHeldChanged: if (controller) controller.held = rowsHeld
    onForgetConfirmed: (site) => { if (controller) controller.forget(site) }
    onForgetAllConfirmed: if (controller) controller.forgetAll()

    function bindController() {
        if (observedController === controller)
            return
        if (observedController) {
            observedController.active = false
            observedController.held = false
        }
        // A confirmation belongs to the input that was shown when it was asked,
        // even when the new profile happens to remember the same domain.
        question = SiteRecordsPage.Question.None
        chosenSite = ""
        observedController = controller
        if (controller) {
            controller.chosenSite = ""
            controller.held = rowsHeld
            controller.active = visible
        }
    }

    // A hidden page need not poll; retirement belongs to the unlock's owner.
    onControllerChanged: bindController()
    onVisibleChanged: if (controller) controller.active = visible
    Component.onCompleted: bindController()
    Component.onDestruction: if (observedController) observedController.active = false
}
