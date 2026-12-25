// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick

// A window to look at the fake one in.
Window {
    id: preview

    // A frame of the third round of the approved look.
    property int frame: 1
    // Or a screen of the fourth one: first-start, create, or one of FakeWindow.
    property string screen

    readonly property bool setup: ["first-start", "create"].includes(screen)

    width: 1440
    height: 900
    minimumWidth: 900
    minimumHeight: 560
    visible: true
    title: "Wakaba"

    Loader {
        anchors.fill: parent
        focus: true
        sourceComponent: preview.setup ? setupComponent : windowComponent
    }
    Component {
        id: windowComponent

        FakeWindow {
            frame: preview.frame
            screen: preview.screen
            focus: true
            Component.onCompleted: settle()
        }
    }
    Component {
        id: setupComponent

        FakeSetup {
            creating: preview.screen === "create"
            focus: true
            // After the form has emptied itself.
            Component.onCompleted: Qt.callLater(settle)
        }
    }
}
