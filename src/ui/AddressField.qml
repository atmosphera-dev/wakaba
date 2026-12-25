// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// Shows the address of the page and takes a new one, unless it only shows it. Escape
// brings the page's address back.
T.TextField {
    id: field

    property string address
    property bool editable: true

    signal entered(string text)

    implicitWidth: 400
    implicitHeight: Theme.addressHeight
    leftPadding: 15
    rightPadding: 15
    font: Theme.addressFont
    color: Theme.ink
    selectionColor: Theme.deepColor(Theme.WindowKind.Profiles)
    selectedTextColor: Theme.onDeep
    verticalAlignment: TextInput.AlignVCenter
    renderType: TextInput.NativeRendering
    selectByMouse: true
    readOnly: !editable
    activeFocusOnTab: true
    text: address
    z: activeFocus ? 1 : 0

    Accessible.name: qsTr("Address")
    onAddressChanged: text = address
    onAccepted: entered(text)
    Keys.onEscapePressed: text = address

    background: Rectangle {
        radius: Theme.tabRadius
        color: Theme.addressField
        border.width: 1
        border.color: Theme.addressFieldBorder

        FocusRing {
            around: Theme.tabRadius
            visible: field.activeFocus
        }
    }

    UiText {
        anchors { fill: parent; leftMargin: field.leftPadding; rightMargin: field.rightPadding }
        visible: field.text === "" && field.preeditText === ""
        text: qsTr("Enter an address")
        font: field.font
        color: Theme.addressHint
        elide: Text.ElideRight
        Accessible.ignored: true
    }
}
