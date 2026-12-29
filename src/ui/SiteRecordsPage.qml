// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The site records of a profile or a guest window: the list on one side, all that is
// kept about one site on the other. Looking at a record is not a visit.
Spread {
    id: page
    minimumLeftWidth: leftPane.minimumWidth
    minimumRightWidth: rightPane.minimumWidth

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
    // Says where the button that leaves this page leads.
    property string closeLabel: qsTr("Close")
    // How forgetting goes; see ForgetQuestion. A site that was forgotten leaves the
    // model.
    property int progress: ForgetQuestion.Progress.Idle
    property alias forgettingSite: siteList.forgettingSite
    property alias forgettingAll: siteList.forgettingAll
    property alias problem: siteList.problem
    property alias loading: siteList.loading
    property bool historyUnavailable: false

    // The site whose record is shown, or empty.
    property string chosenSite
    property int question: SiteRecordsPage.Question.None

    signal forgetConfirmed(string site)
    signal forgetAllConfirmed()
    signal closeRequested()

    readonly property bool working: progress === ForgetQuestion.Progress.Working
    readonly property bool askingAll: question === SiteRecordsPage.Question.ForgetAll

    function choose(site: string) {
        if (working)
            return
        question = SiteRecordsPage.Question.None
        chosenSite = site
    }
    function ask(site: string) {
        if (working)
            return
        chosenSite = site
        question = SiteRecordsPage.Question.ForgetSite
    }
    function askAll() {
        if (!working)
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

    leftLeaf: LeafPane {
        id: leftPane
        contentMinimumWidth: siteList.minimumWidth
        anchors.fill: parent
        pageSide: true
        glyph: "records"
        title: page.handle === "" ? qsTr("Site records")
                                  : qsTr("Site records for %1").arg(page.handle)

        SiteList {
            id: siteList

            anchors.fill: parent
            chosenSite: page.chosenSite
            onSiteChosen: (site) => page.choose(site)
            onForgetRequested: (site) => page.ask(site)
            onForgetAllRequested: page.askAll()
        }
    }
    rightLeaf: LeafPane {
        id: rightPane
        contentMinimumWidth: page.askingAll ? allColumn.minimumWidth
                             : chosen.record ? details.minimumWidth : emptyColumn.minimumWidth
        anchors.fill: parent
        glyph: "disk"
        title: qsTr("What Wakaba remembers")
        closeLabel: page.closeLabel
        onCloseRequested: page.closeRequested()

        SiteDetails {
            id: details
            anchors.fill: parent
            visible: chosen.record && !page.askingAll
            record: chosen.record
            historyUnavailable: page.historyUnavailable
            guest: siteList.guest
            asking: page.question === SiteRecordsPage.Question.ForgetSite
            progress: page.progress
            onForgetRequested: page.ask(page.chosenSite)
            onKept: page.keep()
            onConfirmed: page.forgetConfirmed(page.chosenSite)
        }
        LeafColumn {
            id: emptyColumn
            anchors.fill: parent
            visible: !chosen.record && !page.askingAll

            LeafText {
                words: page.loading ? qsTr("Reading site records...")
                     : page.problem !== "" ? ""
                     : chosen.count === 0 ? qsTr("Nothing.")
                                          : qsTr("Pick a site to see what is kept about it.")
                Layout.topMargin: 0
            }
        }
        LeafColumn {
            id: allColumn
            anchors.fill: parent
            visible: page.askingAll

            ForgetQuestion {
                title: qsTr("Forget all sites?")
                words: qsTr("Everything Wakaba remembers about all of them goes together. You will be signed out everywhere. This cannot be undone.")
                keepText: qsTr("Keep sites")
                forgetText: qsTr("Forget all sites")
                progress: page.progress
                onKept: page.keep()
                onConfirmed: page.forgetAllConfirmed()
            }
        }
    }
}
