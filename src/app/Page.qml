// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Engine
import Wakaba.Ui

// A web page with what it asks, or a message when it stopped working.
FocusScope {
    id: page

    property alias context: pageView.context
    property alias address: pageView.address
    readonly property alias view: pageView
    property alias actionFill: question.actionFill
    // Whether the page waits for an answer.
    readonly property alias asking: question.shown
    // Whether it is the page of the active tab. Otherwise its questions wait.
    property bool shown: true

    // The page was clicked, scrolled, or got a key.
    signal used()

    // Gives the keyboard to the page, or to what it asks.
    function takeFocus() {
        if (question.shown)
            question.takeFocus()
        else
            forceActiveFocus(Qt.OtherFocusReason)
    }
    // The kind's dependent bindings (visibility and the safe default) must all have
    // updated before choosing a button. shownChanged is in the middle of that update.
    function showQuestion() {
        const hadFocus = question.hadFocus
        const asked = pageView.dialogs
        question.show(asked.kind, asked.site, asked.message, asked.suggestion, asked.canSilence)
        if (question.shown && (page.activeFocus || question.kind === QuestionCard.Kind.Close))
            question.takeFocus()
        else if (!question.shown && hadFocus)
            pageView.forceActiveFocus(Qt.OtherFocusReason)
    }

    PageView {
        id: pageView

        anchors.fill: parent
        focus: !pageView.stopped
        Keys.onPressed: (event) => {
            page.used()
            event.accepted = false
        }

        // These only listen.
        PointHandler {
            acceptedButtons: Qt.AllButtons
            onActiveChanged: if (active)
                page.used()
        }
        WheelHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            target: null
            blocking: false
            onWheel: page.used()
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: pageView.stopped
        color: "white"

        Column {
            anchors.centerIn: parent
            spacing: 16

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("This page stopped working")
                font.pixelSize: 20
                color: "black"
            }

            Rectangle {
                id: reloadButton

                objectName: "reloadStoppedPage"
                anchors.horizontalCenter: parent.horizontalCenter
                width: reloadText.implicitWidth + 32
                height: reloadText.implicitHeight + 16
                radius: 6
                color: reloadTap.pressed ? "#d0d0d0" : "#e8e8e8"
                border.width: activeFocus ? 2 : 1
                border.color: activeFocus ? "black" : "#808080"
                focus: pageView.stopped

                Accessible.role: Accessible.Button
                Accessible.name: reloadText.text
                Accessible.onPressAction: pageView.reload()
                Keys.onReturnPressed: pageView.reload()
                Keys.onEnterPressed: pageView.reload()
                Keys.onSpacePressed: pageView.reload()

                Text {
                    id: reloadText

                    anchors.centerIn: parent
                    text: qsTr("Reload")
                    font.pixelSize: 16
                    color: "black"
                }

                TapHandler {
                    id: reloadTap

                    onTapped: pageView.reload()
                }
            }
        }
    }

    QuestionCard {
        id: question

        anchors.fill: parent
        onAccepted: (text) => pageView.dialogs.accept(text)
        onDismissed: pageView.dialogs.dismiss()
        onSilenced: pageView.dialogs.silence()
    }

    BusyCard {
        anchors.fill: parent
        visible: pageView.dialogs.stopping
    }

    Connections {
        target: pageView.dialogs

        function onChanged() {
            page.showQuestion()
        }
    }

    FileChooser {
        request: pageView.files
        shown: page.shown
    }
}
