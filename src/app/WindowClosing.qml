// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import Wakaba.Engine
import Wakaba.Ui

// Asks whether what is in one place of a window may end: first the page of each tab and
// later, when all places that will close have agreed so far, whether to give up what is being
// saved. It ends nothing by itself; see EntryClosing.
Item {
    id: closing

    required property WindowTabs tabs
    required property DownloadList downloads
    property color actionFill

    // Of which this is part. Empty while nobody asks.
    property string round: ""
    readonly property bool waiting: round !== ""
    // Nothing that is being saved has to be kept.
    property bool agreed: false

    // A question about it is there and has to be seen, in the page or over the window.
    signal asking(bool inPage)
    // Not after all: the user stays, or there is something new.
    signal stayed(string round)
    signal pagesReady(string round)
    signal downloadsReady(string round)

    function askPages(request: string) {
        round = request
        agreed = false
        tabs.askToClose(round)
    }
    function askDownloads(request: string) {
        round = request
        if (downloads.saving > 0)
            question.open()
        else
            agree()
    }
    // It may be in another tab.
    function showQuestion() {
        if (question.opened)
            asking(false)
        else if (waiting)
            tabs.askToClose(round)
    }
    function agree() {
        agreed = true
        question.close()
        downloadsReady(round)
    }
    function stay() {
        if (!waiting)
            return
        const left = round
        reset()
        stayed(left)
    }
    function reset() {
        round = ""
        agreed = false
        question.close()
        tabs.stay()
    }
    Connections {
        target: closing.tabs

        function onClosingAsked() {
            closing.asking(true)
        }
        function onStayed() {
            closing.stay()
        }
        function onMayClose(request: string) {
            if (closing.waiting && request === closing.round)
                closing.pagesReady(request)
        }
    }
    Connections {
        target: closing.downloads

        // It can belong to a row that was there already, and asked where to save.
        function onWorkStarted() {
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
            closing.asking(false)
            card.takeFocus()
        }

        contentItem: QuestionCard {
            id: card

            objectName: "closingQuestion"
            kind: question.visible ? QuestionCard.Kind.EndSaving : QuestionCard.Kind.None
            message: closing.downloads.saving === 1
                     ? qsTr("A file is still being saved. It is not kept if you close now.")
                     : qsTr("%1 files are still being saved. They are not kept if you close now.")
                       .arg(closing.downloads.saving)
            actionFill: closing.actionFill
            onAccepted: closing.agree()
            onDismissed: closing.stay()
        }
    }
}
