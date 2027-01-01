// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The button at the end of the top row that opens the menu of the program.
FlatButton {
    id: button

    required property AppMenu menu
    readonly property bool expanded: menu.visible && menu.parent === button

    glyph: expanded ? "" : "menu"
    label: qsTr("Menu")
    tip: menu.visible ? "" : label
    ink: Theme.onDeep
    fill: expanded ? "transparent" : menu.deep
    Accessible.role: Accessible.ButtonMenu
    Accessible.description: ""
    // Qt offers this only for plain buttons.
    Accessible.onPressAction: click()
    onClicked: menu.toggle(button, visualFocus)
}
