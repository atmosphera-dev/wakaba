// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// Moving through pages, the address, and what else the window offers.
Rectangle {
    id: row

    property alias address: field.address
    property alias canSizePage: field.canSizePage
    property alias pageSizePercent: field.pageSizePercent
    signal resetSizeRequested()
    property alias canGoBack: back.enabled
    property alias canGoForward: forward.enabled
    property alias canReload: reload.enabled
    // While the page is loading, the button to reload it stops that instead.
    property bool loading: false
    property alias addressEditable: field.editable
    property alias showClose: buttons.showClose
    property alias closeTarget: buttons.closeTarget
    property alias showRecords: buttons.showRecords
    property alias showSettings: buttons.showSettings
    property alias showConnector: buttons.showConnector
    property alias connectorLines: buttons.connectorLines

    signal backRequested()
    signal forwardRequested()
    signal reloadRequested()
    signal stopRequested()
    signal addressEntered(string text)
    // The kid is done with the address field.
    signal addressLeft()
    signal profileCloseRequested()
    signal recordsRequested()
    signal settingsRequested()
    signal connectorLinesRequested(bool shown)

    function focusAddress(reason: int) {
        field.forceActiveFocus(reason)
        field.selectAll()
    }
    // See AddressField.
    function addressDraft(): var {
        return field.draft()
    }
    function putAddressDraft(draft: var) {
        field.putDraft(draft)
    }
    function showAddress() {
        field.showAddress()
    }

    implicitHeight: content.implicitHeight + 19
    color: Theme.addressRow

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.line
    }

    RowLayout {
        id: content

        anchors { fill: parent; margins: 9; leftMargin: 14; rightMargin: 14; bottomMargin: 10 }
        spacing: 5

        FlatButton {
            id: back

            glyph: "back"
            label: qsTr("Back")
            onClicked: row.backRequested()
        }
        FlatButton {
            id: forward

            glyph: "forward"
            label: qsTr("Forward")
            onClicked: row.forwardRequested()
        }
        FlatButton {
            id: reload

            glyph: row.loading ? "close" : "reload"
            label: row.loading ? qsTr("Stop") : qsTr("Reload")
            onClicked: row.loading ? row.stopRequested() : row.reloadRequested()
        }
        AddressField {
            id: field

            Layout.fillWidth: true
            Layout.minimumWidth: 120
            Layout.leftMargin: 9
            Layout.rightMargin: 9
            onEntered: (text) => row.addressEntered(text)
            onResetSizeRequested: row.resetSizeRequested()
            onEscaped: row.addressLeft()
        }
        PlaceButtons {
            id: buttons

            onProfileCloseRequested: row.profileCloseRequested()
            onRecordsRequested: row.recordsRequested()
            onSettingsRequested: row.settingsRequested()
            onConnectorLinesRequested: (shown) => row.connectorLinesRequested(shown)
        }
    }
}
