// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import Wakaba.Ui

// Says why nothing else of Wakaba is to be seen. Nobody looks at a terminal who clicked on a link.
Window {
    id: window

    // Whether another Wakaba is there and silent. Otherwise this one can't start.
    required property bool waiting

    // It is closed, or the kid has read it.
    signal dismissed()

    width: 560
    height: 360
    minimumWidth: 320
    minimumHeight: 240
    visible: true
    title: "Wakaba"
    color: Theme.leafPage
    onClosing: dismissed()

    LeafPane {
        anchors.fill: parent
        glyph: "book"
        title: "Wakaba"

        LeafColumn {
            anchors.fill: parent
            widest: Theme.sheetWidth

            LeafHeading {
                id: heading

                text: window.waiting ? qsTr("Wakaba doesn't answer") : qsTr("Wakaba can't start")
            }
            LeafText {
                id: explanation

                words: window.waiting
                       ? qsTr("Wakaba is already open, but it seems to be stuck. As soon as it answers, it goes on by itself and this window closes. If that takes too long, close Wakaba and start it again.")
                       : qsTr("Something that Wakaba needs is missing or broken. Try it once more. If you see this again, ask somebody who takes care of this computer.")
            }
            LeafButton {
                look: LeafButton.Look.Main
                text: window.waiting ? qsTr("Stop waiting") : qsTr("Close")
                focus: true
                Layout.topMargin: 24
                Component.onCompleted: forceActiveFocus(Qt.TabFocusReason)
                onClicked: window.close()
            }
        }
    }
    Component.onCompleted: heading.Accessible.announce(heading.text + ". " + explanation.words,
                                                       Accessible.Assertive)
}
