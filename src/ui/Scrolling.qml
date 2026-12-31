// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import InterActive

// How the mouse wheel and a touchpad scroll a Flickable, the same everywhere. Lies in the
// Flickable or beside it.
QtObject {
    id: scrolling

    required property Flickable target
    // Whether the target goes sideways.
    property bool sideways: false

    // Whether the target moves, or fingers are on the touchpad to move it.
    readonly property bool moving: steps.moving || fingers.active || target.moving
    // How far the content is drawn below its place, while it springs back from an end.
    readonly property real shift: fingers.overscrollOffset

    // The user turned the wheel or moved fingers on the touchpad here.
    signal used()

    // For who goes somewhere else in the meantime, even if that is in sight already.
    function stopWheel() {
        steps.stop()
    }

    readonly property WheelSteps wheel: WheelSteps {
        id: steps

        target: scrolling.target
        sideways: scrolling.sideways
        onUsed: scrolling.used()
    }
    // Only does something in Wayland, and only up and down.
    readonly property IAScrollBehavior touchpad: IAScrollBehavior {
        id: fingers

        target: scrolling.sideways ? null : scrolling.target
        source: ScrollAppearance {}
        // From then on it keeps the fingers to itself.
        onMovementStarted: {
            steps.stop()
            scrolling.used()
        }
    }
}
