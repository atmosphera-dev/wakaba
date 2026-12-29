// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry

// Asks whether to really forget something. The keyboard starts on the answer that
// changes nothing, and Escape gives it.
ColumnLayout {
    id: question

    // How forgetting goes. It takes a moment, and can fail.
    enum Progress {
        Idle,
        Working,
        Failed
    }

    property alias title: heading.text
    property alias section: heading.section
    property alias words: explanation.words
    property alias keepText: keep.text
    property string forgetText
    property int progress: ForgetQuestion.Progress.Idle

    signal kept()
    signal confirmed()

    readonly property bool working: progress === ForgetQuestion.Progress.Working
    // Only what was confirmed here can fail here, and not an earlier question.
    readonly property bool failed: sent && progress === ForgetQuestion.Progress.Failed
    property bool sent: false

    function startOver() {
        sent = false
        if (visible)
            keep.forceActiveFocus(Qt.TabFocusReason)
    }

    spacing: 0
    Layout.fillWidth: true
    Keys.onEscapePressed: if (!working)
        kept()
    onVisibleChanged: startOver()
    onTitleChanged: startOver()
    Component.onCompleted: startOver()
    onFailedChanged: if (failed && visible)
        problem.announce()

    LeafHeading {
        id: heading
    }
    LeafText {
        id: explanation
    }
    Flow {
        id: answers

        readonly property rect answerRectangle: Geometry.united(
            Qt.rect(keep.x, keep.y, keep.width, keep.height),
            Qt.rect(forget.x, forget.y, forget.width, forget.height))

        spacing: 14
        Layout.topMargin: 24
        Layout.fillWidth: true

        LeafButton {
            id: keep

            revealRectangle: Qt.rect(answers.answerRectangle.x - x,
                                     answers.answerRectangle.y - y,
                                     answers.answerRectangle.width, answers.answerRectangle.height)

            enabled: !question.working
            onClicked: question.kept()
        }
        LeafButton {
            id: forget

            revealRectangle: Qt.rect(answers.answerRectangle.x - x,
                                     answers.answerRectangle.y - y,
                                     answers.answerRectangle.width, answers.answerRectangle.height)
            look: LeafButton.Look.Danger
            glyph: question.working ? "loading" : "forget"
            text: question.working ? qsTr("Forgetting...") : question.forgetText
            width: Math.min(implicitWidth, question.width)
            onClicked: if (!question.working) {
                question.sent = true
                question.confirmed()
            }
        }
    }
    ProblemText {
        id: problem

        text: question.failed ? qsTr("Wakaba could not forget everything. Try again.") : ""
        Layout.topMargin: 12
    }
}
