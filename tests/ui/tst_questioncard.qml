// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 640
    height: 600

    Item {
        id: elsewhere

        activeFocusOnTab: true
    }
    QuestionCard {
        id: question

        anchors.fill: parent
        site: "fieldbook.example"
    }
    SignalSpy { id: accepted; target: question; signalName: "accepted" }
    SignalSpy { id: dismissed; target: question; signalName: "dismissed" }
    SignalSpy { id: silenced; target: question; signalName: "silenced" }

    TestCase {
        name: "QuestionCard"
        when: windowShown

        function named(name) {
            return Finder.all(question, (item) => item.Accessible.name === name)[0]
        }
        function button(name) {
            return Finder.all(question, (item) => item instanceof FlatButton
                                                  && item.text === name)[0]
        }
        function field() {
            return named("Answer")
        }
        function ask(kind, message, suggestion) {
            question.message = message ?? "Lava is melted rock."
            question.suggestion = suggestion ?? ""
            question.kind = kind
            tryVerify(() => question.ready)
            waitForPolish(root.Window.window)
        }

        function init() {
            question.kind = QuestionCard.Kind.None
            question.site = "fieldbook.example"
            question.canSilence = false
            root.width = 640
            root.height = 600
            elsewhere.forceActiveFocus()
            for (const spy of [accepted, dismissed, silenced])
                spy.clear()
        }

        function test_texts_data() {
            const kinds = QuestionCard.Kind
            return [
                { tag: "message", kind: kinds.Message, heading: "fieldbook.example says",
                  buttons: ["OK"] },
                { tag: "choice", kind: kinds.Choice, heading: "fieldbook.example asks",
                  buttons: ["Cancel", "OK"] },
                { tag: "entry", kind: kinds.Entry, heading: "fieldbook.example asks",
                  buttons: ["Cancel", "OK"] },
                { tag: "leave", kind: kinds.Leave, heading: "Leave this page?",
                  buttons: ["Stay here", "Leave"] },
                { tag: "reload", kind: kinds.Reload, heading: "Reload this page?",
                  buttons: ["Stay here", "Reload"] },
                { tag: "close", kind: kinds.Close, heading: "Close this page?",
                  buttons: ["Stay here", "Close"] },
                { tag: "end saving", kind: kinds.EndSaving, heading: "Close this window?",
                  buttons: ["Stay here", "Close"] }
            ]
        }
        function test_texts(data) {
            ask(data.kind)
            const shown = Finder.all(question, (item) => item instanceof FlatButton)
            compare(shown.map((item) => item.text), data.buttons)
            verify(named(data.heading))
            compare(!!field(), data.kind === QuestionCard.Kind.Entry)
            const expected = question.aboutLeaving && data.kind !== QuestionCard.Kind.EndSaving
                ? "What you typed or changed on this page may be lost."
                : "Lava is melted rock."
            verify(named(expected))
        }

        function test_answers() {
            ask(QuestionCard.Kind.Choice)
            mouseClick(button("Cancel"))
            compare(dismissed.count, 1)
            mouseClick(button("OK"))
            compare(accepted.count, 1)
            compare(accepted.signalArguments[0][0], "")
        }

        // Something nobody has read can't be answered.
        function test_notRightAway() {
            question.kind = QuestionCard.Kind.Choice
            question.canSilence = true
            verify(!question.ready)
            question.takeFocus()
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Escape)
            mouseClick(button("Stop these messages"))
            compare(accepted.count + dismissed.count + silenced.count, 0)
            tryVerify(() => question.ready)
            question.takeFocus()
            keyClick(Qt.Key_Return)
            compare(accepted.count, 1)
            // The next one again needs its time.
            question.kind = QuestionCard.Kind.None
            question.kind = QuestionCard.Kind.Message
            verify(!question.ready)
        }

        function test_entry() {
            ask(QuestionCard.Kind.Entry, "Which one?", "Etna")
            compare(field().text, "Etna")
            question.takeFocus()
            verify(field().activeFocus)
            for (const letter of "Fuji")
                keyClick(letter)
            keyClick(Qt.Key_Return)
            compare(accepted.signalArguments[0][0], "Fuji")
            // Nothing of the last answer is left.
            question.kind = QuestionCard.Kind.None
            ask(QuestionCard.Kind.Entry, "And now?", "")
            compare(field().text, "")
        }

        // In a low window the card scrolls. The next question is read from its beginning.
        function test_nextOneStartsAtTheTop() {
            root.height = 150
            ask(QuestionCard.Kind.Leave)
            const area = Finder.all(question, (item) => item instanceof ScrollArea)[0]
            verify(area.contentLength > area.height)
            question.takeFocus()
            tryVerify(() => area.offset > 0)
            question.kind = QuestionCard.Kind.None
            elsewhere.forceActiveFocus()
            ask(QuestionCard.Kind.Leave)
            compare(area.offset, 0)
        }

        function test_escape() {
            ask(QuestionCard.Kind.Choice)
            question.takeFocus()
            keyClick(Qt.Key_Escape)
            compare(dismissed.count, 1)
            question.kind = QuestionCard.Kind.None
            ask(QuestionCard.Kind.Message)
            question.takeFocus()
            keyClick(Qt.Key_Escape)
            compare(accepted.count, 1)
        }

        // Enter must not lose what was typed.
        function test_leavingIsNotTheFirstChoice() {
            ask(QuestionCard.Kind.Leave)
            question.takeFocus()
            verify(button("Stay here").activeFocus)
        }

        function test_focus() {
            ask(QuestionCard.Kind.Message)
            verify(elsewhere.activeFocus)
            verify(!question.hadFocus)
            question.takeFocus()
            question.kind = QuestionCard.Kind.None
            verify(question.hadFocus)

            ask(QuestionCard.Kind.Message)
            question.takeFocus()
            elsewhere.forceActiveFocus()
            question.kind = QuestionCard.Kind.None
            verify(!question.hadFocus)
        }

        // The page lies under a veil, the card on it is plain.
        function test_plate() {
            question.kind = QuestionCard.Kind.Message
            question.message = "Lava"
            waitForPolish(root.Window.window)
            const picture = grabImage(question)
            const middle = Math.round(question.width / 2)
            verify(Qt.colorEqual(picture.pixel(middle, 40), Theme.card))
            verify(!Qt.colorEqual(picture.pixel(4, question.height - 4), Theme.card))
        }

        function test_silence() {
            ask(QuestionCard.Kind.Message)
            verify(!button("Stop these messages"))
            question.canSilence = true
            waitForPolish(root.Window.window)
            mouseClick(button("Stop these messages"))
            compare(silenced.count, 1)
        }

        // The page can't push the buttons or the site's name out of sight.
        function test_longTexts_data() {
            return [
                { tag: "wide", width: 640 },
                { tag: "narrow", width: 220 }
            ]
        }
        function test_longTexts(data) {
            root.width = data.width
            question.site = "wikipedia.org." + "a".repeat(200) + ".evil.example"
            question.canSilence = true
            ask(QuestionCard.Kind.Entry, "All your files\n".repeat(200), "x".repeat(2000))
            const parts = [button("OK"), button("Cancel"), button("Stop these messages"), field()]
            for (const part of parts) {
                verify(part)
                const place = Finder.placeIn(part, question)
                verify(place.x >= 0 && place.x + place.width <= question.width, part.text)
                verify(place.y >= 0 && place.y + place.height <= question.height, part.text)
            }
            const heading = Finder.all(question,
                                       (item) => item.Accessible.role === Accessible.Heading)[0]
            verify(heading.text.endsWith(".evil.example asks"), heading.text)
        }

        // A site's text is never markup.
        function test_plainText() {
            ask(QuestionCard.Kind.Message, "<b>bold</b><img src='http://127.0.0.1/x'>")
            const words = named("<b>bold</b><img src='http://127.0.0.1/x'>")
            compare(words.textFormat, Text.PlainText)
        }

        function test_pageGetsNothing() {
            ask(QuestionCard.Kind.Message)
            const veil = question.childAt(2, question.height - 2)
            verify(veil)
        }
    }
}
