// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

// A list of places of the bar to choose from, inside of another menu.
PlainMenu {
    id: menu

    // For the entry that opens it; see MenuEntry.
    property bool offered: true
    property string glyph
    // Some of those in ProfileEntries, in their order.
    property var places: []
    // Whether the chosen one opens in a window of its own, only to be told here.
    property bool inNewWindow: false

    signal chosen(int kind, string name)

    Instantiator {
        model: menu.places
        delegate: PlaceEntry {
            required property var modelData

            text: modelData.name
            picture: modelData.picture
            locked: modelData.locked && modelData.lockProgress === ProfileButton.LockProgress.Done
            inNewWindow: menu.inNewWindow
            onTriggered: menu.chosen(modelData.kind, modelData.name)
        }
        onObjectAdded: (index, object) => menu.insertItem(index, object as PlaceEntry)
        onObjectRemoved: (index, object) => menu.removeItem(object as PlaceEntry)
    }
}
