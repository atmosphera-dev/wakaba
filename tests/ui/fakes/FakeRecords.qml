// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui

// The site records page with fake data. Forgetting skyclub.example fails.
SiteRecordsPage {
    id: page

    readonly property FakeRecordsModel fakeRecords: FakeRecordsModel {}
    // The sites to forget now.
    property list<string> forgetting

    records: fakeRecords
    handle: "school"
    glyphOf: (site) => ({ "fieldbook.example": "mountain", "skyclub.example": "moon",
                          "atlas.example": "book" })[site] ?? "globe"
    onForgetConfirmed: (site) => {
        forgetting = [site]
        progress = ForgetQuestion.Progress.Working
        answer.start()
    }
    onForgetAllConfirmed: {
        forgetting = []
        progress = ForgetQuestion.Progress.Working
        answer.start()
    }

    Timer {
        id: answer

        interval: 300
        onTriggered: {
            const failed = page.forgetting[0] === "skyclub.example"
            page.progress = failed ? ForgetQuestion.Progress.Failed : ForgetQuestion.Progress.Idle
            if (page.forgetting.length === 0)
                page.fakeRecords.forgetAll()
            else if (!failed)
                page.fakeRecords.forget(page.forgetting[0])
        }
    }
}
