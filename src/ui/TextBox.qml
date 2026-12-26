// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// One line of text in a form.
T.TextField {
    id: box

    property string label

    implicitWidth: 200
    implicitHeight: Theme.formControl
    leftPadding: 15
    rightPadding: 15
    font: Theme.leafFont
    color: Theme.ink
    selectionColor: Theme.deepColor(Theme.WindowKind.Profiles)
    selectedTextColor: Theme.onDeep
    verticalAlignment: TextInput.AlignVCenter
    renderType: TextInput.NativeRendering
    selectByMouse: true
    activeFocusOnTab: true
    z: activeFocus ? 1 : 0
    Accessible.name: label

    background: Rectangle {
        radius: Theme.tabRadius
        color: Theme.passwordField
        border.width: 1
        border.color: Theme.addressFieldBorder

        FocusRing {
            around: Theme.tabRadius
            visible: box.activeFocus
        }
    }
}
