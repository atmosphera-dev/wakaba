// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

import "Geometry.js" as Geometry

// The tabs in a row, and a button for a new one. The model has the roles tabId,
// title and loading, and can have asking. Tabs get narrower until their titles can just be told apart;
// after that the row scrolls, and the active tab is brought into view. A compact strip
// keeps the whole titles instead and scrolls earlier.
Item {
    id: strip

    property alias tabs: repeater.model
    property int activeTab: 0
    property alias canAdd: add.enabled
    property bool canClose: true
    property bool compact: false
    // Gives the icon of a tab that is not loading.
    property var glyphOf: (tabId) => "globe"

    signal tabChosen(int tabId)
    signal tabCloseRequested(int tabId)
    // A tab was dragged to this place among the others.
    signal tabMoved(int tabId, int row)
    signal newTabRequested()

    // Compact tabs share the room that is left between them, up to a point.
    readonly property int gap: compact ? Geometry.sharedGap(width - add.width - natural,
                                                            repeater.count, 4, 14)
                                       : 4
    readonly property real available: width - add.width - gap
    readonly property int tabWidth: Geometry.tabWidth(available, repeater.count, gap,
                                                      Theme.tabNarrow, Theme.tab)

    // The widths of all compact tabs together.
    property real natural: 0
    readonly property Item focused: Window.activeFocusItem

    function revealFocus() {
        if (focused && Geometry.isInside(focused, row)) {
            const place = focused.mapToItem(row, 0, 0, focused.width, focused.height)
            area.showFocused(place.x, place.width)
        }
    }
    onFocusedChanged: Qt.callLater(revealFocus)

    function widthOf(row: int): real {
        const tab = repeater.itemAt(row) as TabItem
        return !tab ? 0 : compact ? Math.min(Theme.tab, tab.naturalWidth) : tabWidth
    }
    // The mouse drags this tab, and is this far from the start of the first one.
    function drag(tabId: int, row: int, pointer: real) {
        const lengths = Array.from({ length: repeater.count }, (_, index) => widthOf(index))
        const to = Geometry.rowForDrag(pointer, row, lengths, gap)
        if (to !== row)
            tabMoved(tabId, to)
    }
    function measure() {
        let sum = 0
        for (let row = 0; compact && row < repeater.count; ++row)
            sum += widthOf(row)
        natural = sum
    }
    function refreshTabs() {
        measure()
        showActive()
    }
    function showTab(row: int) {
        let start = 0
        for (let before = 0; before < row; ++before)
            start += widthOf(before) + gap
        area.show(start, widthOf(row))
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
    onCompactChanged: Qt.callLater(refreshTabs)

    ScrollArea {
        id: area

        width: Math.min(contentLength, strip.available)
        height: parent.height
        contentLength: strip.compact
                       ? strip.natural + strip.gap * Math.max(0, repeater.count - 1)
                       : Geometry.rowLength(repeater.count, strip.tabWidth, strip.gap)

        Row {
            id: row

            spacing: strip.gap

            Repeater {
                id: repeater

                onItemAdded: Qt.callLater(strip.refreshTabs)
                onItemRemoved: Qt.callLater(strip.refreshTabs)

                TabItem {
                    id: tab

                    required property int index
                    required property int tabId
                    required property bool loading
                    // A model can do without the role asking.
                    required property var model

                    required title
                    compact: strip.compact
                    width: compact ? Math.min(Theme.tab, naturalWidth) : strip.tabWidth
                    onNaturalWidthChanged: if (strip.compact)
                        Qt.callLater(strip.measure)
                    asking: model.asking ?? false
                    glyph: loading ? "loading" : strip.glyphOf(tabId) // qmllint disable use-proper-function
                    active: tabId === strip.activeTab
                    canClose: strip.canClose
                    onChosen: strip.tabChosen(tabId)
                    onCloseRequested: strip.tabCloseRequested(tabId)
                    onDragged: (scenePosition) =>
                        strip.drag(tabId, index, row.mapFromItem(null, scenePosition).x)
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
