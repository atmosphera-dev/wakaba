// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// Shows a file or folder dialog of the desktop while it is wanted. It is only loaded then.
Loader {
    id: loader

    property bool wanted: false

    // What the kid answered. Closing the dialog from here is no answer.
    signal accepted()
    signal rejected()

    function update() {
        if (!wanted)
            keeper.close()
        active = wanted
    }

    active: false
    onWantedChanged: update()
    Component.onCompleted: update()
    Component.onDestruction: keeper.close()
    onLoaded: keeper.open(item, Window.window)

    DialogKeeper {
        id: keeper
    }
    Connections {
        target: loader.item
        ignoreUnknownSignals: true

        function onAccepted() {
            if (loader.wanted)
                loader.accepted()
        }
        function onRejected() {
            if (loader.wanted)
                loader.rejected()
        }
    }
}
