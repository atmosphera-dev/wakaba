// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import "Words.js" as Words

LeafPane {
    id: page

    signal createRequested()
    signal guestChosen()
    signal noProfileChosen()

    property string guestIcon: Theme.defaultIcon(Theme.WindowKind.Guest)
    property string noProfileIcon: Theme.defaultIcon(Theme.WindowKind.NoProfile)

    function startOver() {
        if (visible)
            create.forceActiveFocus(Qt.TabFocusReason)
    }

    glyph: "book"
    title: qsTr("Welcome")
    onVisibleChanged: startOver()
    Component.onCompleted: startOver()

    component Option: GridLayout {
        id: option

        property alias heading: heading.text
        property alias description: description.words
        property alias picture: picture.source
        property alias action: slot.data

        columns: width < 600 ? 2 : 3
        columnSpacing: 16
        rowSpacing: 12
        Layout.fillWidth: true
        Layout.topMargin: 20
        RoundedPicture {
            id: picture

            Layout.preferredWidth: 44
            Layout.preferredHeight: 44
        }
        ColumnLayout {
            spacing: 0
            Layout.fillWidth: true
            LeafHeading {
                id: heading
                section: true
            }
            LeafText {
                id: description
            }
        }
        RowLayout {
            id: slot
            Layout.column: option.columns - 1
            Layout.row: option.columns === 3 ? 0 : 1
            Layout.alignment: option.columns === 3 ? Qt.AlignRight : Qt.AlignLeft
        }
    }

    LeafColumn {
        anchors.fill: parent
        widest: Theme.sheetWidth

        Brand {
            sourceSize.width: 224
            Layout.bottomMargin: 16
        }
        LeafHeading {
            text: qsTr("Want Wakaba to remember?")
        }
        LeafText {
            words: qsTr("Pick what Wakaba keeps between visits.")
        }
        LeafRule {}
        Option {
            heading: qsTr("Password profile")
            picture: ProfileIcons.picture(Theme.defaultIcon(Theme.WindowKind.Profiles), 44)
            description: qsTr("Unlock it to save site records on this computer. Your password keeps them encrypted. Wakaba forgets each site after a week without a visit. You can forget it sooner.")
            action: LeafButton {
                id: create
                look: LeafButton.Look.Main
                glyph: "add"
                text: qsTr("Create a profile")
                onClicked: page.createRequested()
            }
        }
        LeafRule {}
        Option {
            heading: qsTr("Guest")
            picture: ProfileIcons.picture(page.guestIcon, 44)
            description: qsTr("%1 Use Guest if you need to sign in.").arg(Words.guestExplanation())
            action: LeafButton {
                text: qsTr("Use Guest")
                onClicked: page.guestChosen()
            }
        }
        LeafRule {}
        Option {
            heading: qsTr("No profile")
            picture: ProfileIcons.picture(page.noProfileIcon, 44)
            description: qsTr("%1 Use this if you're just reading.").arg(Words.noProfileExplanation())
            action: LeafButton {
                text: qsTr("Use no profile")
                onClicked: page.noProfileChosen()
            }
        }
    }
}
