// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Dialogs

// A window to look at the fake one in.
Window {
    id: preview

    // A frame of the third or fifth round of the approved look; see FakeWindow.
    property int frame: 1
    // Or a screen of the fourth one: first-start, create, or one of FakeWindow. With
    // profiles everything about profiles works; "meow" unlocks those that are there.
    // new-profiles starts without any.
    property string screen

    readonly property bool connected: ["profiles", "new-profiles"].includes(screen)
    readonly property bool setup: ["first-start", "create"].includes(screen)

    width: 1440
    height: 900
    minimumWidth: 900
    minimumHeight: 560
    visible: true
    title: "Wakaba"

    Loader {
        id: view

        anchors.fill: parent
        focus: true
        sourceComponent: preview.setup ? setupComponent
                       : preview.connected ? profilesComponent : windowComponent
    }
    // Only what is on the screen can be opened.
    Timer {
        interval: 100
        running: true
        onTriggered: {
            const setup = view.item as FakeSetup
            setup?.settle()
            const window = view.item as FakeWindow
            window?.settle()
        }
    }
    Component {
        id: windowComponent

        FakeWindow {
            frame: preview.frame
            screen: preview.screen
            focus: true
            onQuitRequested: Qt.quit()
        }
    }
    Component {
        id: setupComponent

        FakeSetup {
            creating: preview.screen === "create"
            focus: true
        }
    }
    Component {
        id: profilesComponent

        FakeProfilesWindow {
            id: profilesWindow

            focus: true
            onPictureRequested: dialog.open()
            Component.onCompleted: {
                fake.delay = 600
                if (preview.screen === "profiles") {
                    for (const handle of ["school", "personal", "general"])
                        fake.add(handle, "meow")
                }
            }

            FileDialog {
                id: dialog

                nameFilters: ["Pictures (*.png *.jpg *.jpeg *.gif *.webp *.svg)", "All files (*)"]
                onAccepted: profilesWindow.controller.choosePicture(selectedFile)
            }
        }
    }
}
