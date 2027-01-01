// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui

// The site records page with fake data. Forgetting skyclub.example fails.
SiteRecordsPage {
    id: page

    readonly property FakeRecordsModel fakeRecords: FakeRecordsModel {}
    records: fakeRecords
    handle: "school"
    glyphOf: (site) => ({ "fieldbook.example": "mountain", "skyclub.example": "moon",
                          "atlas.example": "book" })[site] ?? "globe"
    onForgetConfirmed: (site) => {
        forgettingSites = forgettingSites.concat([site])
        progress = ForgetQuestion.Progress.Working
        answer.start()
    }
    onForgetAllConfirmed: {
        forgettingAll = true
        progress = ForgetQuestion.Progress.Working
        answer.start()
    }

    Timer {
        id: answer

        interval: 300
        onTriggered: {
            const site = page.forgettingSites[0]
            const failed = site === "skyclub.example"
            const all = page.forgettingAll
            page.forgettingAll = false
            page.forgettingSites = page.forgettingSites.slice(1)
            page.progress = page.forgettingSites.length > 0 ? ForgetQuestion.Progress.Working
                          : failed ? ForgetQuestion.Progress.Failed : ForgetQuestion.Progress.Idle
            if (all)
                page.fakeRecords.forgetAll()
            else if (!failed)
                page.fakeRecords.forget(site)
            if (page.forgettingSites.length > 0)
                restart()
        }
    }
}
