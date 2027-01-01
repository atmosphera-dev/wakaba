// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes
import QtQuick.Layouts
import QtQuick.Templates as T

// The menu of the program, which opens below the button that asks for it. What can't be
// done is not in it. It says what is wanted once it is closed, so that whatever comes
// next can have the keyboard.
PlainMenu {
    id: menu

    property bool canOpenTab: false
    property bool canFind: false
    property bool canSizePage: false
    property int pageSizePercent: 100
    signal pageSizeRequested(int step)
    // Whether there is a source side that can be shown and hidden, and whether it is
    // shown now.
    property bool hasSource: false
    property bool sourceShown: false
    property bool hasSettings: false

    // Whether the keyboard opened it, and goes on with what was chosen.
    property bool byKeyboard: false
    property color deep: Theme.deepColor(Theme.WindowKind.Profiles)

    signal newTabRequested()
    signal newWindowRequested()
    signal findRequested()
    signal sourceToggled()
    signal settingsRequested()
    signal aboutRequested()
    signal quitRequested()

    // Opens the menu at this button, or closes it.
    function toggle(button: Item, byKeyboard: bool) {
        if (visible) {
            close()
            return
        }
        parent = button
        menu.byKeyboard = byKeyboard
        open()
    }
    // The first entry that is there, or -1.
    function firstOffered(): int {
        for (let i = 0; i < count; ++i) {
            if ((itemAt(i) as MenuEntry)?.offered)
                return i
        }
        return -1
    }

    // The signal of the entry that was chosen.
    property var chosen: null
    readonly property FocusKeeper focusKeeper: FocusKeeper {}

    title: qsTr("Wakaba menu")
    x: parent ? parent.width - width : 0
    y: parent ? parent.height : 0
    // Scroll inside the space below the button, even in a very short window.
    readonly property real fullHeight: contentItem.implicitHeight + topPadding + bottomPadding
    implicitHeight: parent && parent.Window.window
            ? Math.min(fullHeight, parent.Window.window.height
                       - parent.mapToItem(null, 0, parent.height).y - bottomMargin)
            : fullHeight

    // One outline around the list and its handle.
    background: Item {
        id: plate

        readonly property real rise: menu.visible ? menu.parent.height : 0
        readonly property real span: menu.visible ? menu.parent.width : 0
        readonly property real leftEdge: width - span + 0.5
        readonly property real rightEdge: width - 0.5
        readonly property real bottomEdge: height - 0.5
        readonly property real corner: Theme.cardRadius
        readonly property real cap: Theme.controlRadius

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.GeometryRenderer
            ShapePath {
                fillColor: Theme.card
                strokeColor: Theme.cardBorder
                strokeWidth: 1
                PathSvg {
                    path: `M ${plate.corner} 0.5 H ${plate.leftEdge}
                           V ${-plate.rise + plate.cap}
                           Q ${plate.leftEdge} ${-plate.rise + 0.5} ${plate.leftEdge + plate.cap} ${-plate.rise + 0.5}
                           H ${plate.rightEdge - plate.cap}
                           Q ${plate.rightEdge} ${-plate.rise + 0.5} ${plate.rightEdge} ${-plate.rise + plate.cap}
                           V ${plate.bottomEdge - plate.corner}
                           Q ${plate.rightEdge} ${plate.bottomEdge} ${plate.rightEdge - plate.corner} ${plate.bottomEdge}
                           H ${plate.corner}
                           Q 0.5 ${plate.bottomEdge} 0.5 ${plate.bottomEdge - plate.corner}
                           V ${plate.corner} Q 0.5 0.5 ${plate.corner} 0.5 Z`
                }
            }
        }
        Icon {
            anchors { right: parent.right; bottom: parent.top }
            width: plate.span
            height: plate.rise
            name: "menu"
            color: menu.deep
        }
    }
    onAboutToShow: {
        chosen = null
        focusKeeper.note(parent)
    }
    onOpened: if (byKeyboard)
        currentIndex = firstOffered()
    onClosed: {
        focusKeeper.giveBack()
        const signal = chosen
        chosen = null
        if (signal)
            signal()
    }

    MenuEntry {
        offered: menu.canOpenTab
        text: qsTr("New tab")
        glyph: "add"
        keys: "Ctrl+T"
        onTriggered: menu.chosen = menu.newTabRequested
    }
    MenuEntry {
        text: qsTr("New window")
        glyph: "window"
        keys: "Ctrl+N"
        onTriggered: menu.chosen = menu.newWindowRequested
    }
    MenuLine {}
    // A single stop in the menu. Left and Right change size without closing it.
    T.MenuItem {
        id: sizeRow

        visible: menu.canSizePage
        height: menu.canSizePage ? implicitHeight : 0
        implicitHeight: Theme.control
        implicitWidth: Theme.menuWidth
        activeFocusOnTab: visible
        text: qsTr("Page size")
        Accessible.name: qsTr("Page size %1%").arg(menu.pageSizePercent)
        Accessible.description: qsTr("Left for smaller, Right for larger, Enter to reset")
        Keys.onLeftPressed: if (smaller.enabled) menu.pageSizeRequested(-1)
        Keys.onRightPressed: if (larger.enabled) menu.pageSizeRequested(1)
        Keys.onReturnPressed: menu.pageSizeRequested(0)
        Keys.onEnterPressed: menu.pageSizeRequested(0)
        Keys.onSpacePressed: menu.pageSizeRequested(0)
        background: Rectangle {
            radius: Theme.controlRadius - 2
            color: sizeRow.highlighted ? Theme.menuCurrent : "transparent"
        }
        contentItem: RowLayout {
            spacing: 0
            UiText {
                Layout.leftMargin: 13
                Layout.fillWidth: true
                text: sizeRow.text
                font: Theme.controlFont
                Accessible.ignored: true
            }
            FlatButton {
                id: smaller
                label: qsTr("Smaller page")
                glyph: "minus"
                enabled: menu.pageSizePercent > 50
                onClicked: menu.pageSizeRequested(-1)
            }
            PageSizeReset {
                percent: menu.pageSizePercent
                fill: Theme.addressField
                onClicked: menu.pageSizeRequested(0)
            }
            FlatButton {
                id: larger
                label: qsTr("Larger page")
                glyph: "add"
                enabled: menu.pageSizePercent < 300
                onClicked: menu.pageSizeRequested(1)
            }
        }
    }
    MenuLine { offered: menu.canSizePage }
    MenuEntry {
        offered: menu.canFind
        text: qsTr("Find in page")
        glyph: "find"
        keys: "Ctrl+F"
        onTriggered: menu.chosen = menu.findRequested
    }
    MenuEntry {
        offered: menu.hasSource
        text: menu.sourceShown ? qsTr("Hide the source") : qsTr("Show the source")
        glyph: "code"
        onTriggered: menu.chosen = menu.sourceToggled
    }
    MenuEntry {
        offered: menu.hasSettings
        text: qsTr("Settings")
        glyph: "settings"
        onTriggered: menu.chosen = menu.settingsRequested
    }
    MenuEntry {
        text: qsTr("About Wakaba")
        glyph: "about"
        onTriggered: menu.chosen = menu.aboutRequested
    }
    MenuLine {}
    MenuEntry {
        text: qsTr("Quit")
        glyph: "quit"
        keys: "Ctrl+Q"
        onTriggered: menu.chosen = menu.quitRequested
    }
}
