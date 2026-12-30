// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Says which side of the book is shown where there is only room for one, and turns over to the
// other. It stands in the heading of that side. A click only asks; whoever owns it turns over.
// With the keyboard it is one stop, and Left and Right ask.
Rectangle {
    id: sides

    objectName: "sideSwitch"

    property bool showsSource: false

    // The reason is Qt.TabFocusReason when the keyboard did it.
    signal wanted(bool source, int reason)

    function takeKeyboard(reason: int) {
        (showsSource ? source : page).forceActiveFocus(reason)
    }

    implicitWidth: buttons.implicitWidth + 4
    implicitHeight: buttons.implicitHeight + 4
    radius: Theme.controlRadius + 2
    color: Theme.sideSwitch
    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Side of the book")
    Keys.onLeftPressed: if (showsSource)
        wanted(false, Qt.TabFocusReason)
    Keys.onRightPressed: if (!showsSource)
        wanted(true, Qt.TabFocusReason)

    component Side: FlatButton {
        required property bool ofSource

        readonly property bool made: sides.showsSource === ofSource

        implicitHeight: 32
        gap: 6
        ink: Theme.labelInk
        fill: made ? Theme.sideShown : "transparent"
        edge: made ? Theme.labelInk : "transparent"
        font: made ? Theme.sideShownFont : Theme.sideFont
        activeFocusOnTab: made
        Accessible.role: Accessible.RadioButton
        Accessible.checkable: true
        Accessible.checked: made
        onClicked: sides.wanted(ofSource, visualFocus ? Qt.TabFocusReason : Qt.OtherFocusReason)
    }

    Row {
        id: buttons

        anchors.centerIn: parent
        spacing: 2

        Side {
            id: page

            objectName: "pageSide"
            ofSource: false
            glyph: "book"
            text: qsTr("Page")
        }
        Side {
            id: source

            objectName: "sourceSide"
            ofSource: true
            glyph: "code"
            text: qsTr("Source")
        }
    }
}
