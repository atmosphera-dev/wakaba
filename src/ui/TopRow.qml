// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

Rectangle {
    id: row

    required property AppMenu menu
    required property color deep
    property bool compact: false
    property bool browsing: true
    property string status
    property string glyph
    property string explanation
    property bool explained: false
    property alias tabs: strip.tabs
    property alias activeTab: strip.activeTab
    property alias tabGlyphOf: strip.glyphOf
    property alias canAddTabs: strip.canAdd
    property alias canCloseTabs: strip.canClose

    signal tabChosen(int tabId)
    signal tabCloseRequested(int tabId)
    signal tabMoved(int tabId, int row)
    signal newTabRequested()
    signal explanationToggled()

    function focusMode(reason: int) {
        mode.forceActiveFocus(reason)
    }
    function toggleMenu() {
        menu.toggle(button, true)
    }

    implicitHeight: Theme.control + 13
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.line
    }
    RowLayout {
        anchors { fill: parent; leftMargin: 14; rightMargin: 14; topMargin: 6; bottomMargin: 7 }
        spacing: row.compact ? 0 : 5

        UiText {
            visible: row.width >= 520
            text: "Wakaba"
            font: Theme.brandFont
            Layout.rightMargin: 11
        }
        TabStrip {
            id: strip

            visible: row.browsing
            compact: row.compact
            Layout.fillWidth: true
            // Keep room for one whole tab, its focus ring and the add button.
            Layout.minimumWidth: Theme.tab + Theme.control + 14
            // The strip's implicit width includes the gaps computed from its allocation.
            Layout.preferredWidth: Layout.minimumWidth
            onTabChosen: (tabId) => row.tabChosen(tabId)
            onTabCloseRequested: (tabId) => row.tabCloseRequested(tabId)
            onTabMoved: (tabId, index) => row.tabMoved(tabId, index)
            onNewTabRequested: row.newTabRequested()
        }
        Item {
            visible: !row.browsing
            Layout.fillWidth: true
        }
        FlatButton {
            id: mode

            text: row.status
            glyph: row.glyph
            tip: row.explained ? "" : row.explanation
            ink: row.deep
            horizontalPadding: row.compact ? 7 : 13
            Layout.minimumWidth: Theme.control
            Layout.fillWidth: true
            Layout.maximumWidth: implicitWidth
            Layout.rightMargin: 6
            focusPolicy: row.browsing ? Qt.StrongFocus : Qt.NoFocus
            activeFocusOnTab: row.browsing
            Accessible.role: row.browsing ? Accessible.Button : Accessible.StaticText
            onClicked: if (row.browsing)
                           row.explanationToggled()
        }
        MenuButton {
            id: button

            menu: row.menu
        }
    }
}
