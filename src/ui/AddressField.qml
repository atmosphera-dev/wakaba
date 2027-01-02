// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

import "Fields.js" as Fields

// Shows the address of the page and takes a new one, unless it only shows it. Escape
// brings the page's address back. What is being typed stays, whatever the page does.
T.TextField {
    id: field

    property string address
    property bool canSizePage: false
    property int pageSizePercent: 100
    signal resetSizeRequested()
    property bool editable: true
    // Whether the text is something the kid is typing and not the address of the page.
    property bool edited: false

    signal entered(string text)
    // Escape was pressed although there was nothing to bring back.
    signal escaped()

    // What is being typed, or nothing.
    function draft(): var {
        return edited ? text : undefined
    }
    // Puts it back, or shows the address of the page.
    function putDraft(draft: var) {
        edited = draft !== undefined
        Fields.replaceText(field, edited ? draft : address)
    }
    // The page has not gone to what was entered. Its address counts again.
    function showAddress() {
        if (!edited)
            text = address
    }

    implicitWidth: 400
    implicitHeight: Theme.addressHeight
    leftPadding: 15
    rightPadding: 15 + (reset.visible ? reset.width : 0)
    font: Theme.addressFont
    color: Theme.ink
    selectionColor: Theme.deepColor(Theme.WindowKind.Profiles)
    selectedTextColor: Theme.onDeep
    verticalAlignment: TextInput.AlignVCenter
    renderType: TextInput.NativeRendering
    selectByMouse: true
    readOnly: !editable
    activeFocusOnTab: true
    // The start says whose page it is. Only somebody who types needs to see the end.
    autoScroll: activeFocus
    text: address
    z: activeFocus ? 1 : 0

    Accessible.name: qsTr("Address")
    onAddressChanged: showAddress()
    onTextEdited: edited = true
    onAccepted: {
        edited = false
        entered(text)
    }
    Keys.onEscapePressed: {
        const wasAddress = text === address
        putDraft(undefined)
        if (wasAddress)
            escaped()
    }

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

    PageSizeReset {
        id: reset

        anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
        visible: field.canSizePage && percent !== 100
        percent: field.pageSizePercent
        onClicked: field.resetSizeRequested()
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
