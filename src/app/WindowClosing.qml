// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import Wakaba.Engine
import Wakaba.Ui

// Decides whether a window may close. Asks one question at a time: first the page, then,
// while something is being saved, whether that should end. Until both have said yes,
// nothing is closed.
Item {
    id: closing

    required property PageView view
    required property DownloadList downloads
    property color actionFill

    // Nobody has anything against it any more.
    property bool agreed: false

    // The window should close now.
    signal closeWanted()

    function ask() {
        if (!question.opened)
            view.askToClose()
    }
    function agree() {
        agreed = true
        question.close()
        downloads.cancelAll()
        closeWanted()
    }

    Connections {
        target: closing.view

        function onMayClose() {
            if (closing.downloads.saving > 0)
                question.open()
            else
                closing.agree()
        }
    }
    Connections {
        target: closing.downloads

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
        onOpened: card.takeFocus()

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
                closing.view.stay()
            }
        }
    }
}
