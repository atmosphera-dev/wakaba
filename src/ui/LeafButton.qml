// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// A button on a leaf. What a leaf is for is filled, everything else has a border.
FlatButton {
    enum Look {
        Plain,
        Main,
        Danger
    }

    property int look: LeafButton.Look.Plain

    readonly property bool plain: look === LeafButton.Look.Plain

    implicitHeight: 44
    horizontalPadding: plain ? 18 : 17
    font: Theme.profileFont
    lineHeight: 21
    ink: plain ? Theme.blue : Theme.onDeep
    fill: plain ? Theme.quietButton
        : look === LeafButton.Look.Danger ? Theme.danger
                                          : Theme.blue
    edge: plain ? Theme.quietButtonBorder : "transparent"
}
