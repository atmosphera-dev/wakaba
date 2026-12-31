// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// The look of every menu. It holds MenuEntry and MenuLine items, and its title is only
// for those who can't see it.
T.Menu {
    id: menu

    implicitWidth: Theme.menuWidth + leftPadding + rightPadding
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
    padding: 6
    margins: 6
    overlap: 0
    // A menu inside of it opens beside it.
    cascade: true

    background: CardPlate {}
    contentItem: ListView {
        id: list

        implicitHeight: contentHeight
        readonly property bool scrolling: scroll.moving
        model: menu.contentModel
        currentIndex: menu.currentIndex
        // The native menu owns keyboard navigation and skips separators.
        keyNavigationEnabled: false
        interactive: contentHeight > height
        clip: interactive
        Accessible.role: Accessible.PopupMenu
        Accessible.name: menu.title

        Scrolling {
            id: scroll
            target: list
        }
    }
}
