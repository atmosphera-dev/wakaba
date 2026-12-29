// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import Wakaba.Engine
import Wakaba.Ui

// Decides whether a window may close. Asks one question at a time: first the page of each
// tab, then, while something is being saved, whether that should end. Until all have said
// yes, nothing is closed.
Item {
    id: closing

    required property WindowTabs tabs
    required property DownloadList downloads
    property color actionFill

    // Nobody has anything against it any more.
    property bool agreed: false
    property bool preparing: false
    // Whether the window was told to close and the user hasn't answered no.
    property bool waiting: false
    // A profiles coordinator collects every owner's pages before any downloads.
    property bool pagesOnly: false
    property bool downloadsOnly: false
    property string round: ""
    property int nextRound: 0

    // The window should close now.
    signal closeWanted()
    // A question about it is there and has to be seen.
    signal asking()
    // The user keeps the window open.
    signal stayed(string round)
    signal ready(string round)
    signal pagesReady(string round)

    function askPages(request: string) {
        round = request
        pagesOnly = true
        downloadsOnly = false
        waiting = true
        tabs.askToClose(round)
    }
    function askDownloads(request: string) {
        round = request
        pagesOnly = false
        downloadsOnly = true
        waiting = true
        if (downloads.saving > 0)
            question.open()
        else
            agree()
    }

    function ask() {
        if (!waiting)
            round = "window-" + (++nextRound)
        pagesOnly = false
        downloadsOnly = false
        waiting = true
        if (question.opened)
            asking()
        else
            tabs.askToClose(round)
    }
    function stay() {
        if (!waiting)
            return
        waiting = false
        tabs.stay()
        stayed(round)
    }
    function reset() {
        waiting = false
        agreed = false
        pagesOnly = false
        downloadsOnly = false
        round = ""
        question.close()
        tabs.stay()
    }
    function agree() {
        agreed = true
        question.close()
        if (preparing || downloadsOnly) {
            ready(round)
        } else {
            downloads.cancelAll()
            closeWanted()
        }
    }
    // Downloads agreed during preparation end only after all windows agree.
    onPreparingChanged: if (!preparing && agreed && !downloadsOnly)
        downloads.cancelAll()
    Connections {
        target: closing.tabs

        function onClosingAsked() {
            closing.asking()
        }
        function onStayed() {
            closing.stay()
        }
        function onMayClose(request: string) {
            if (!closing.waiting || request !== closing.round)
                return
            if (closing.pagesOnly)
                closing.pagesReady(request)
            else if (closing.downloads.saving > 0)
                question.open()
            else
                closing.agree()
        }
    }
    Connections {
        target: closing.downloads

        // Approval belongs to the work present when it was given. New offers take it
        // back while another window is still asking; no download is cancelled yet.
        function onRowsInserted() {
            if (closing.waiting && closing.agreed)
                closing.stay()
        }

        // Done while the question was there: nothing would be lost any more.
        function onSavingChanged() {
            if (question.opened && !closing.agreed && closing.downloads.saving === 0)
                closing.agree()
        }
    }

    // Over the whole window, because it is about all of it. The keyboard stays in it, and
    // goes back afterwards.
    T.Popup {
        id: question

        parent: T.Overlay.overlay
        width: parent?.width ?? 0
        height: parent?.height ?? 0
        modal: true
        focus: true
        closePolicy: T.Popup.NoAutoClose
        onOpened: {
            closing.asking()
            card.takeFocus()
        }

        contentItem: QuestionCard {
            id: card

            objectName: "closingQuestion"
            kind: question.visible ? QuestionCard.Kind.EndSaving : QuestionCard.Kind.None
            message: closing.downloads.saving === 1
                     ? qsTr("A file is still being saved. It is not kept if you close the window now.")
                     : qsTr("%1 files are still being saved. They are not kept if you close the window now.")
                       .arg(closing.downloads.saving)
            actionFill: closing.actionFill
            onAccepted: closing.agree()
            onDismissed: {
                question.close()
                closing.stay()
            }
        }
    }
}
