// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 640
    height: 400

    MouseArea {
        id: page

        property int clicks: 0

        anchors.fill: parent
        onClicked: ++clicks
    }
    BusyCard {
        id: card

        anchors.fill: parent
    }

    TestCase {
        name: "BusyCard"
        when: windowShown

        function test_pageGetsNothing() {
            mouseClick(root, 320, 300)
            compare(page.clicks, 0)
            card.visible = false
            mouseClick(root, 320, 300)
            compare(page.clicks, 1)
        }

        function test_texts() {
            card.visible = true
            waitForPolish(root.Window.window)
            for (const text of ["The messages are stopped", "This page is still busy."]) {
                const shown = Finder.all(card, (item) => item instanceof UiText
                                                         && item.text === text)
                compare(shown.length, 1)
                verify(!shown[0].truncated)
            }
        }
    }
}
