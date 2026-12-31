// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// One entry of a PlainMenu.
T.MenuItem {
    id: entry

    // An entry that isn't offered takes no room, and the keyboard passes it.
    property bool offered: true
    property string glyph
    // The keys that do the same, only to be read here.
    property string keys
    property color fill: "transparent"
    property color ink: Theme.ink
    // What stands before the text.
    property Component symbol: Icon {
        name: entry.glyph
        size: 18
        color: entry.enabled ? entry.ink : Theme.dimInk
        opacity: entry.enabled ? 1 : 0.6
    }

    implicitWidth: Theme.menuWidth
    implicitHeight: Theme.control
    visible: offered
    height: offered ? implicitHeight : 0
    activeFocusOnTab: offered
    hoverEnabled: true
    leftPadding: 13
    rightPadding: 13
    font: Theme.controlFont
    Accessible.name: text
    Accessible.description: keys
    Accessible.onPressAction: click()

    contentItem: RowLayout {
        spacing: 11

        Loader {
            sourceComponent: entry.symbol
        }
        UiText {
            text: entry.text
            font: entry.font
            color: entry.enabled ? entry.ink : Theme.dimInk
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        UiText {
            visible: entry.keys !== ""
            text: entry.keys
            font: Theme.profileStateFont
            color: Theme.dimInk
        }
        // Another menu opens there.
        Icon {
            visible: entry.subMenu !== null
            name: "down"
            rotation: -90
            size: 14
            color: entry.enabled ? entry.ink : Theme.dimInk
        }
    }
    background: Rectangle {
        radius: Theme.controlRadius - 2
        color: entry.highlighted && entry.enabled ? Theme.menuCurrent : entry.fill
        border.width: entry.highlighted && entry.enabled && entry.fill.a > 0 ? 2 : 0
        border.color: Theme.outline
    }
}
