// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 300
    height: 200

    ScrollArea {
        id: area

        anchors.fill: parent
        anchors.margins: 10
        vertical: true
        contentLength: field.parent.y + 400

        // What is over the field, like a form with a message that comes and goes.
        Item {
            y: message.height

            Rectangle {
                id: field

                y: 60
                width: 100
                height: 40
                activeFocusOnTab: true
            }
            Rectangle {
                id: other

                y: 300
                width: 100
                height: 40
                activeFocusOnTab: true
            }
            Rectangle {
                id: last

                y: 260
                width: 100
                height: 20
                activeFocusOnTab: true
            }
        }
        Item {
            id: message
        }
        MouseArea {
            id: pressed

            width: 20
            height: 1000
            x: 200
        }
    }

    TestCase {
        name: "ScrollArea"
        when: windowShown

        // Nothing here waits for a frame: the area moves with its content.
        function isShown(item) {
            const place = Finder.placeIn(item, area)
            return place.top >= 0 && place.bottom <= area.height
        }
        function init() {
            root.forceActiveFocus()
            message.height = 0
            area.height = 180
            area.scrollTo(0)
        }
        function wheel(steps) {
            mouseWheel(area, 100, 100, 0, 120 * steps)
            tryCompare(area, "scrolledByHand", false)
        }

        function test_contentMovesUnderTheFocus() {
            field.forceActiveFocus()
            compare(area.offset, 0)
            message.height = 150
            verify(isShown(field))
            verify(area.offset > 0)
            other.forceActiveFocus()
            verify(isShown(other))
            message.height = 0
            verify(isShown(other))
            message.height = 29
            verify(isShown(other))
        }
        function test_areaGetsSmaller() {
            other.forceActiveFocus()
            area.anchors.bottomMargin = 80
            verify(isShown(other))
            area.anchors.bottomMargin = 10
        }
        function test_whatTheKidScrolledStays() {
            other.forceActiveFocus()
            verify(isShown(other))
            wheel(10)
            compare(area.offset, 0)
            message.height = 29
            compare(area.offset, 0)
            area.anchors.bottomMargin = 80
            compare(area.offset, 0)
            area.anchors.bottomMargin = 10

            // Until it is asked for, or in sight again.
            area.showFocus()
            verify(isShown(other))
            wheel(10)
            wheel(-10)
            verify(isShown(other))
            message.height = 150
            verify(isShown(other))
            wheel(10)
            field.forceActiveFocus()
            verify(isShown(field))
        }
        function test_keyboardWinsOverTheWheel() {
            other.forceActiveFocus()
            mouseWheel(area, 100, 100, 0, 1200)
            verify(area.scrolledByHand)
            // In sight already, so that nothing has to move for it.
            last.forceActiveFocus()
            verify(!area.scrolledByHand)
            verify(isShown(last))
        }
        // Nothing goes away from under the mouse.
        function test_contentMovesWhilePressed() {
            field.forceActiveFocus()
            mousePress(pressed, 5, 5)
            message.height = 150
            compare(area.offset, 0)
            mouseRelease(pressed, 5, 5)
            tryVerify(() => isShown(field))
        }
        function test_pressedFieldStays() {
            area.scrollTo(80)
            verify(!isShown(field))
            mousePress(pressed, 5, 100)
            field.forceActiveFocus()
            mouseRelease(pressed, 5, 100)
            wait(0)
            compare(area.offset, 80)
        }
    }
}
