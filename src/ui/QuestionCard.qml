// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import "Geometry.js" as Geometry

// A question on a card. One that a page asks lies over the page's half only: the rest of
// the window can still be used.
FocusScope {
    id: question

    // In the order of wakaba::PageDialogs::Kind. The last one is not asked by a page.
    enum Kind {
        None,
        Message,
        Choice,
        Entry,
        Leave,
        Reload,
        Close,
        EndSaving
    }

    property int kind: QuestionCard.Kind.None
    // Who asks, if that is known.
    property string site
    property string message
    property string suggestion
    // Whether the page asked before.
    property bool canSilence: false
    property color actionFill: Theme.deepColor(Theme.WindowKind.Profiles)

    signal accepted(string text)
    signal dismissed()
    signal silenced()

    readonly property bool shown: kind !== QuestionCard.Kind.None
    readonly property bool aboutLeaving: kind >= QuestionCard.Kind.Leave
    // Not right away: a key or click meant for the page must not answer something nobody
    // has read yet.
    property bool ready: false
    // Whether the keyboard was here until the question went away.
    property bool hadFocus: false

    // Everything about a question at once, so that it is complete when it shows.
    function show(kind: int, site: string, message: string, suggestion: string,
                  canSilence: bool) {
        question.site = site
        question.message = message
        question.suggestion = suggestion
        question.canSilence = canSilence
        question.kind = kind
    }
    // For a keyboard that was used in the page before.
    function takeFocus() {
        if (kind === QuestionCard.Kind.Entry) {
            entry.selectAll()
            entry.forceActiveFocus(Qt.OtherFocusReason)
        } else {
            // What was typed is safe unless somebody chooses to lose it.
            (aboutLeaving ? no : yes).forceActiveFocus(Qt.OtherFocusReason)
        }
    }
    function accept() {
        if (ready)
            accepted(kind === QuestionCard.Kind.Entry ? entry.text : "")
    }
    function dismiss() {
        if (ready)
            dismissed()
    }
    readonly property Item focused: Window.activeFocusItem
    function revealFocus() {
        if (!focused || !Geometry.isInside(focused, card))
            return
        const target = Geometry.isInside(focused, buttons) ? buttons : focused
        const place = target.mapToItem(card, 0, 0, target.width, target.height)
        area.showFocused(place.y, place.height)
    }
    onFocusedChanged: Qt.callLater(revealFocus)
    onHeightChanged: Qt.callLater(revealFocus)

    visible: shown
    onActiveFocusChanged: if (activeFocus || shown)
        hadFocus = activeFocus
    onShownChanged: {
        ready = false
        if (!shown)
            return
        hadFocus = activeFocus
        entry.text = suggestion
        scroller.contentY = 0
    }
    // It can wait in a hidden tab before anybody sees it.
    onVisibleChanged: {
        ready = false
        if (visible) {
            pause.restart()
            Qt.callLater(announce)
        } else {
            pause.stop()
        }
    }
    function announce() {
        if (visible)
            question.Accessible.announce(heading.text + " " + words.text, Accessible.Assertive)
    }
    // A message has nothing to say no to.
    Keys.onEscapePressed: kind === QuestionCard.Kind.Message ? accept() : dismiss()

    Timer {
        id: pause

        interval: 400
        onTriggered: question.ready = true
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.veil

        // The page stands still, so it gets nothing.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            onWheel: (wheel) => wheel.accepted = true
        }
    }

    ScrollArea {
        id: area

        readonly property real side: Math.min(Theme.cardMargin, parent.width / 20)

        x: Math.round((parent.width - width) / 2)
        y: Math.round(side)
        width: Math.min(Theme.cardWidth, parent.width - 2 * side)
        height: Math.max(0, Math.min(card.height, question.height - 2 * y))
        vertical: true
        contentLength: card.height
        onHeightChanged: Qt.callLater(question.revealFocus)

        CardPlate {
            id: card

            width: area.width
            height: content.implicitHeight + (again.visible ? again.height : 0)
            onHeightChanged: Qt.callLater(question.revealFocus)
            Accessible.role: Accessible.Dialog
            Accessible.name: heading.text

            ColumnLayout {
                id: content

                width: parent.width
                spacing: 0

                RowLayout {
                    id: top

                    spacing: 10
                    Layout.margins: Theme.cardPadding
                    Layout.bottomMargin: 10

                    Icon {
                        name: question.kind === QuestionCard.Kind.Message ? "globe" : "question"
                        Layout.alignment: Qt.AlignTop
                    }
                    UiText {
                        id: heading

                        // The end of a long name says whose site it is.
                        TextMetrics {
                            id: name

                            font: heading.font
                            text: question.site || qsTr("Something on this page")
                            elide: Text.ElideLeft
                            elideWidth: Math.max(60, card.width - 2 * Theme.cardPadding - Theme.icon - 14)
                        }

                        text: {
                            switch (question.kind) {
                            case QuestionCard.Kind.Leave: return qsTr("Leave this page?")
                            case QuestionCard.Kind.Reload: return qsTr("Reload this page?")
                            case QuestionCard.Kind.Close: return qsTr("Close this page?")
                            case QuestionCard.Kind.EndSaving: return qsTr("Close this window?")
                            case QuestionCard.Kind.Message: return qsTr("%1 says").arg(name.elidedText)
                            default: return qsTr("%1 asks").arg(name.elidedText)
                            }
                        }
                        font: Theme.noticeFont
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                        Accessible.role: Accessible.Heading
                        Accessible.name: text
                    }
                }
                Flickable {
                    id: scroller

                    // What is left of the page's half for a long text.
                    readonly property real room: question.height - 2 * area.y - top.implicitHeight
                                                 - buttons.implicitHeight - 66
                                                 - (entry.visible ? entry.implicitHeight + 12 : 0)
                                                 - (again.visible ? again.height : 0)

                    // Always there, or the text would be laid out anew when it scrolls.
                    readonly property int barRoom: 8

                    visible: words.text !== ""
                    contentWidth: width
                    contentHeight: words.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    pixelAligned: true
                    interactive: contentHeight > height
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.cardPadding
                    Layout.rightMargin: Theme.cardPadding - barRoom
                    Layout.preferredHeight: Math.min(words.implicitHeight, Math.max(48, room))
                    T.ScrollBar.vertical: ThinScrollBar {}

                    Scrolling {
                        target: scroller
                    }

                    UiText {
                        id: words

                        width: scroller.width - scroller.barRoom
                        text: question.aboutLeaving && question.kind !== QuestionCard.Kind.EndSaving
                              ? qsTr("What you typed or changed on this page may be lost.")
                              : question.message
                        wrapMode: Text.Wrap
                        Accessible.role: Accessible.StaticText
                        Accessible.name: text
                    }
                }
                T.TextField {
                    id: entry

                    visible: question.kind === QuestionCard.Kind.Entry
                    implicitHeight: Theme.addressHeight
                    leftPadding: 13
                    rightPadding: 13
                    font: Theme.addressFont
                    color: Theme.ink
                    selectionColor: question.actionFill
                    selectedTextColor: Theme.onDeep
                    verticalAlignment: TextInput.AlignVCenter
                    renderType: TextInput.NativeRendering
                    activeFocusOnTab: true
                    Layout.fillWidth: true
                    Layout.topMargin: 12
                    Layout.leftMargin: Theme.cardPadding
                    Layout.rightMargin: Theme.cardPadding
                    Accessible.name: qsTr("Answer")
                    Accessible.description: words.text
                    onAccepted: question.accept()

                    background: Rectangle {
                        radius: Theme.controlRadius
                        color: Theme.passwordField
                        border.width: 1
                        border.color: Theme.addressFieldBorder

                        FocusRing {
                            visible: entry.activeFocus
                        }
                    }
                }
                RowLayout {
                    id: buttons

                    spacing: Theme.controlGap
                    Layout.margins: Theme.cardPadding
                    Layout.topMargin: 16
                    Layout.alignment: Qt.AlignRight

                    FlatButton {
                        id: no

                        visible: question.kind !== QuestionCard.Kind.Message
                        text: question.aboutLeaving ? qsTr("Stay here") : qsTr("Cancel")
                        horizontalPadding: 14
                        onClicked: question.dismiss()
                    }
                    FlatButton {
                        id: yes

                        text: {
                            switch (question.kind) {
                            case QuestionCard.Kind.Leave: return qsTr("Leave")
                            case QuestionCard.Kind.Reload: return qsTr("Reload")
                            case QuestionCard.Kind.Close:
                            case QuestionCard.Kind.EndSaving: return qsTr("Close")
                            default: return qsTr("OK")
                            }
                        }
                        ink: Theme.onDeep
                        fill: question.actionFill
                        horizontalPadding: 24
                        onClicked: question.accept()
                    }
                }
            }

            Rectangle {
                id: again

                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
                visible: question.canSilence
                height: stop.height + 14
                color: Theme.notice
                bottomLeftRadius: Theme.cardRadius - 1
                bottomRightRadius: Theme.cardRadius - 1

                Rectangle {
                    width: parent.width
                    height: 1
                    color: Theme.line
                }
                RowLayout {
                    anchors { fill: parent; leftMargin: Theme.cardPadding; rightMargin: 13 }
                    spacing: Theme.controlGap

                    UiText {
                        text: qsTr("It asked before.")
                        font: Theme.controlFont
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    FlatButton {
                        id: stop

                        text: qsTr("Stop these messages")
                        horizontalPadding: 14
                        onClicked: if (question.ready)
                            question.silenced()
                    }
                }
            }
        }
    }
}
