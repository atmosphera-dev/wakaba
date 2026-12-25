// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes

// The wakaba leaf, which is also an open book.
Item {
    id: mark

    property real size: 32

    readonly property real grid: 36

    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true

    Shape {
        width: mark.grid
        height: mark.grid
        scale: mark.size / mark.grid
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: "#ffda36"
            strokeColor: "transparent"

            PathSvg { path: "M18 33L3 22V3L18 12Z" }
        }
        ShapePath {
            fillColor: "#1da565"
            strokeColor: "transparent"

            PathSvg { path: "M18 33L33 22V3L18 12Z" }
        }
        ShapePath {
            fillColor: "transparent"
            strokeColor: "#153b31"
            strokeWidth: 2
            joinStyle: ShapePath.RoundJoin

            PathSvg { path: "M18 33L3 22V3L18 12L33 3V22ZM18 12V33" }
        }
    }
}
