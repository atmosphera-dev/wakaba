// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// What there is to choose from while there are no profiles: how much Wakaba
// remembers, and for how long.
Spread {
    id: page
    minimumLeftWidth: leftPane.minimumWidth
    minimumRightWidth: rightPane.minimumWidth

    signal createRequested()
    signal guestWindowRequested()
    signal noProfileWindowRequested()

    function startOver() {
        if (visible)
            create.forceActiveFocus(Qt.TabFocusReason)
    }

    onVisibleChanged: startOver()
    Component.onCompleted: startOver()

    leftLeaf: LeafPane {
        id: leftPane
        contentMinimumWidth: leftColumn.minimumWidth
        anchors.fill: parent
        pageSide: true
        glyph: "disk"
        title: qsTr("With a password")

        LeafColumn {
            id: leftColumn
            anchors.fill: parent
            widest: Theme.setupColumn
            margin: Theme.setupMargin

            LeafHeading {
                text: qsTr("Want Wakaba to remember?")
                font: Theme.setupTitleFont
                line: Theme.setupTitleLine
            }
            LeafText {
                words: qsTr("Make a profile to keep things between visits.")
            }
            LeafRule {}
            LeafHeading {
                section: true
                glyph: "lock"
                text: qsTr("Password profile")
            }
            LeafText {
                words: qsTr("Unlock it to save site records on this computer. Your password keeps them encrypted.")
            }
            LeafText {
                words: qsTr("Wakaba forgets each site after a week without a visit. You can forget it sooner.")
            }
            LeafButton {
                id: create

                look: LeafButton.Look.Main
                glyph: "add"
                text: qsTr("Create a profile")
                Layout.topMargin: 24
                onClicked: page.createRequested()
            }
        }
    }
    rightLeaf: LeafPane {
        id: rightPane
        contentMinimumWidth: rightColumn.minimumWidth
        anchors.fill: parent
        glyph: "unlock"
        title: qsTr("Without a password")

        LeafColumn {
            id: rightColumn
            anchors.fill: parent
            widest: Theme.setupColumn
            margin: Theme.setupMargin

            LeafHeading {
                text: qsTr("Just browsing?")
                font: Theme.setupTitleFont
                line: Theme.setupTitleLine
            }
            LeafText {
                words: qsTr("Open a separate window. Pick what it remembers.")
            }
            LeafRule {}
            LeafHeading {
                section: true
                glyph: "guest"
                text: qsTr("Guest")
            }
            LeafText {
                words: qsTr("Kept in memory until you close this window, then gone.")
            }
            LeafButton {
                glyph: "guest"
                text: qsTr("New guest window")
                ink: Theme.deepColor(Theme.WindowKind.Guest)
                Layout.topMargin: 24
                onClicked: page.guestWindowRequested()
            }
            LeafRule {}
            LeafHeading {
                section: true
                glyph: "noProfile"
                text: qsTr("No profile")
            }
            LeafText {
                words: qsTr("Nothing about the sites you visit is kept, not even until you close the tab.")
            }
            LeafButton {
                glyph: "noProfile"
                text: qsTr("New no-profile window")
                ink: Theme.deepColor(Theme.WindowKind.NoProfile)
                Layout.topMargin: 24
                onClicked: page.noProfileWindowRequested()
            }
        }
    }
}
