// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 400
    height: 200

    FlatButton {
        id: button

        glyph: "lock"
        text: "Lock"
    }
    FlatButton {
        id: stacked

        y: 60
        width: 127
        glyph: "guest"
        text: "Forget all the sites"
        stacked: true
        horizontalPadding: 6
        verticalPadding: 6
    }
    SignalSpy {
        id: clicks

        target: button
        signalName: "clicked"
    }

    TestCase {
        name: "Controls"
        when: windowShown

        function textIn(item) {
            return Finder.all(item, (child) => child instanceof UiText)[0]
        }

        function init() {
            button.enabled = true
            button.text = "Lock"
            button.label = Qt.binding(() => button.text)
            clicks.clear()
        }

        function test_click() {
            mouseClick(button)
            button.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Space)
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Enter)
            compare(clicks.count, 4)
            button.enabled = false
            mouseClick(button)
            compare(clicks.count, 4)
        }

        function test_ringOnlyForTheKeyboard() {
            const ring = () => Finder.all(button, (item) => item instanceof FocusRing).length
            mouseClick(button)
            compare(ring(), 0)
            stacked.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Backtab)
            verify(button.activeFocus)
            compare(ring(), 1)
        }

        function test_name() {
            compare(button.Accessible.name, "Lock")
            button.text = ""
            button.label = "Settings"
            compare(button.Accessible.name, "Settings")
        }

        function test_textIsShown() {
            compare(textIn(button).lineCount, 1)
            verify(!textIn(button).truncated)
            fuzzyCompare(Finder.centerY(textIn(button), button), button.height / 2, 0.51)
            compare(textIn(stacked).lineCount, 2)
            compare(stacked.height, 72)
            // Icon and text share a middle.
            const icon = Finder.all(stacked, (item) => item instanceof Icon)[0]
            fuzzyCompare(Finder.centerX(icon, stacked), Finder.centerX(textIn(stacked), stacked),
                         0.51)
        }

        function test_smallestSize() {
            button.text = ""
            tryCompare(button, "width", Theme.control)
            compare(button.height, Theme.control)
        }
    }
}
