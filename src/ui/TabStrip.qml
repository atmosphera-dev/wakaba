// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

import "Geometry.js" as Geometry

// The tabs in a row, and a button for a new one. The model has the roles tabId,
// title and loading. Tabs get narrower until their titles can just be told apart;
// after that the row scrolls, and the active tab is brought into view.
Item {
    id: strip

    property alias tabs: repeater.model
    property int activeTab: 0
    property alias canAdd: add.enabled
    property bool canClose: true
    // Gives the icon of a tab that is not loading.
    property var glyphOf: (tabId) => "globe"

    signal tabChosen(int tabId)
    signal tabCloseRequested(int tabId)
    signal newTabRequested()

    readonly property int gap: 4
    readonly property real available: width - add.width - gap
    readonly property int tabWidth: Geometry.tabWidth(available, repeater.count, gap,
                                                      Theme.tabNarrow, Theme.tab)

    function showTab(row: int) {
        area.show(row * (tabWidth + gap), tabWidth)
    }
    function showActive() {
        for (let row = 0; row < repeater.count; ++row) {
            if ((repeater.itemAt(row) as TabItem)?.active)
                showTab(row)
        }
    }

    implicitWidth: area.contentLength + gap + add.implicitWidth
    implicitHeight: Theme.control
    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Tabs")
    onAvailableChanged: Qt.callLater(showActive)
    onTabWidthChanged: Qt.callLater(showActive)

    ScrollArea {
        id: area

        width: Math.min(contentLength, strip.available)
        height: parent.height
        contentLength: Geometry.rowLength(repeater.count, strip.tabWidth, strip.gap)

        Row {
            spacing: strip.gap

            Repeater {
                id: repeater

                TabItem {
                    id: tab

                    required property int index
                    required property int tabId
                    required property bool loading

                    required title
                    width: strip.tabWidth
                    glyph: loading ? "loading" : strip.glyphOf(tabId)
                    active: tabId === strip.activeTab
                    canClose: strip.canClose
                    onChosen: strip.tabChosen(tabId)
                    onCloseRequested: strip.tabCloseRequested(tabId)
                    onIndexChanged: Qt.callLater(strip.showActive)
                    onActiveChanged: Qt.callLater(strip.showActive)
                    onKeyboardInsideChanged: if (keyboardInside)
                        strip.showTab(index)
                }
            }
        }
    }
    FlatButton {
        id: add

        anchors { left: area.right; leftMargin: repeater.count > 0 ? strip.gap : 0 }
        glyph: "add"
        label: qsTr("Add tab")
        onClicked: strip.newTabRequested()
    }
}
