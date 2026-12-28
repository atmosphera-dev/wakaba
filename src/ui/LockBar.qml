// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The row above the page of a locked profile: which one it is, the settings, and the menu.
Rectangle {
    id: bar

    property string handle
    property string reason
    // Whether it is really locked, and not just about to be.
    property bool done: true
    property bool showSettings: true
    property color fill: Theme.deepColor(Theme.WindowKind.Profiles)
    required property AppMenu menu

    readonly property alias menuButton: menuButton

    signal settingsRequested()

    implicitHeight: content.implicitHeight + 19
    color: Theme.addressRow

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.line
    }

    RowLayout {
        id: content

        anchors { fill: parent; margins: 9; leftMargin: 14; rightMargin: 14; bottomMargin: 10 }
        spacing: 11

        Item {
            Layout.fillWidth: true
        }
        // Looks like the button that says the mode of an open profile, but there is
        // nothing to open here.
        FlatButton {
            glyph: bar.done ? "lock" : "unlock"
            text: (bar.done ? qsTr("%1: locked") : qsTr("%1: not locked yet")).arg(bar.handle)
            tip: bar.reason
            ink: Theme.onDeep
            fill: bar.fill
            horizontalPadding: 13
            focusPolicy: Qt.NoFocus
            activeFocusOnTab: false
            Accessible.role: Accessible.StaticText
        }
        FlatButton {
            visible: bar.showSettings
            glyph: "settings"
            label: qsTr("Settings")
            onClicked: bar.settingsRequested()
        }
        MenuButton {
            id: menuButton

            menu: bar.menu
        }
    }
}
