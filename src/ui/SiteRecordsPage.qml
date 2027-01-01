// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

// Looking at a record is not a visit. The selected record opens under its row.
LeafPane {
    id: page
    glyph: "records"
    title: handle === "" ? qsTr("Site records") : qsTr("Site records for %1").arg(handle)

    // What is asked before it is done.
    enum Question {
        None,
        ForgetSite,
        ForgetAll
    }

    // For the roles see SiteRecord.
    property alias records: siteList.records
    property alias glyphOf: siteList.glyphOf
    // The profile, or empty in a guest window.
    property alias handle: siteList.handle
    // How forgetting goes; see ForgetQuestion. A site that was forgotten leaves the
    // model.
    property int progress: ForgetQuestion.Progress.Idle
    property alias forgettingSites: siteList.forgettingSites
    property alias forgettingAll: siteList.forgettingAll
    property alias problem: siteList.problem
    property alias loading: siteList.loading
    readonly property alias rowsHeld: siteList.rowsHeld
    property bool historyUnavailable: false

    // The site whose record is shown, or empty.
    property string chosenSite
    property int question: SiteRecordsPage.Question.None

    signal forgetConfirmed(string site)
    signal forgetAllConfirmed()

    // How forgetting the chosen site goes. Another one may be in work.
    readonly property int chosenProgress: forgettingAll || forgettingSites.includes(chosenSite)
            ? ForgetQuestion.Progress.Working
            : progress === ForgetQuestion.Progress.Working ? ForgetQuestion.Progress.Idle : progress
    readonly property bool askingAll: question === SiteRecordsPage.Question.ForgetAll

    function choose(site: string) {
        if (forgettingAll)
            return
        question = SiteRecordsPage.Question.None
        chosenSite = site
    }
    function ask(site: string) {
        if (forgettingAll || forgettingSites.includes(site))
            return
        chosenSite = site
        question = SiteRecordsPage.Question.ForgetSite
    }
    function askAll() {
        if (!forgettingAll)
            question = SiteRecordsPage.Question.ForgetAll
    }
    // Nothing is forgotten; the keyboard goes back to where the question came from.
    function keep() {
        const all = askingAll
        question = SiteRecordsPage.Question.None
        if (all)
            siteList.focusForgetAll()
        else
            siteList.focusSite()
    }

    RecordSource {
        id: chosen

        model: page.records
        site: page.chosenSite
        // The site is gone, and the question with it.
        onRecordChanged: if (!record && page.chosenSite !== "") {
            Qt.callLater(page.dropGone)
        }
        onCountChanged: Qt.callLater(page.dropGone)
    }
    function dropGone() {
        chosen.find()
        const lost = chosenSite !== "" && !chosen.record
        if (lost)
            chosenSite = ""
        if (chosen.count === 0 || lost && !askingAll) {
            const asked = question !== SiteRecordsPage.Question.None
            question = SiteRecordsPage.Question.None
            if (asked)
                siteList.focusSite()
        }
    }

    SiteList {
        id: siteList

        anchors.fill: parent
        chosenSite: page.chosenSite
        chosenIndex: chosen.record?.index ?? -1
        onSiteChosen: (site) => page.choose(site === page.chosenSite ? "" : site)
        onForgetRequested: (site) => page.ask(site)
        onForgetAllRequested: page.askAll()
        details: SiteDetails {
            margin: 14
            sideMargin: 16
            record: chosen.record
            historyUnavailable: page.historyUnavailable
            guest: siteList.guest
            asking: page.question === SiteRecordsPage.Question.ForgetSite
            progress: page.chosenProgress
            onForgetRequested: page.ask(page.chosenSite)
            onKept: page.keep()
            onConfirmed: page.forgetConfirmed(page.chosenSite)
        }
        askingAll: page.askingAll
        question: LeafColumn {
            margin: 12

            ForgetQuestion {
                title: qsTr("Forget all sites?")
                words: qsTr("Everything Wakaba remembers about all of them goes together. You will be signed out everywhere. This cannot be undone.")
                keepText: qsTr("Keep sites")
                forgetText: qsTr("Forget all sites")
                progress: !page.forgettingAll && page.progress === ForgetQuestion.Progress.Working
                          ? ForgetQuestion.Progress.Idle : page.progress
                onKept: page.keep()
                onConfirmed: page.forgetAllConfirmed()
            }
        }
    }
}
