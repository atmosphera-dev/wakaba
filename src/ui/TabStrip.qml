// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// The tabs in a row, and a button for a new one. The model has the roles tabId,
// title and loading.
RowLayout {
    id: strip

    property alias tabs: repeater.model
    property int activeTab: 0
    // Gives the icon of a tab that is not loading.
    property var glyphOf: (tabId) => "globe"

    signal tabChosen(int tabId)
    signal tabCloseRequested(int tabId)
    signal newTabRequested()

    spacing: 4
    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Tabs")

    Repeater {
        id: repeater

        TabItem {
            id: tab

            required property int tabId
            required property bool loading

            required title
            glyph: loading ? "loading" : strip.glyphOf(tabId)
            active: tabId === strip.activeTab
            Layout.fillWidth: true
            Layout.minimumWidth: Theme.tabNarrow
            Layout.preferredWidth: Theme.tab
            Layout.maximumWidth: Theme.tab
            onChosen: strip.tabChosen(tabId)
            onCloseRequested: strip.tabCloseRequested(tabId)
        }
    }
    FlatButton {
        glyph: "add"
        label: qsTr("Add tab")
        onClicked: strip.newTabRequested()
    }
    Item {
        Layout.fillWidth: true
    }
}
