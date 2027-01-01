// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

FlatButton {
    required property int percent

    text: qsTr("%1%").arg(percent)
    label: qsTr("Page size %1. Reset to 100%").arg(text)
    tip: qsTr("Reset page size to 100%")
    implicitHeight: 28
    implicitWidth: 58
    horizontalPadding: 4
    fill: Theme.card
    edge: Theme.cardBorder
}
