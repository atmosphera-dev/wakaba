// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes

// The line between an element and its source. Both ends are in this item's
// coordinates.
Shape {
    id: line

    property point start
    property point end
    property color color: Theme.outline
    // On a dark page the line has a light rim and the start is light.
    property color rimColor: "transparent"
    property color startColor: color

    // Where it is drawn. That follows once everything around has its place: before Qt 6.12,
    // a shape that changes twice before a frame stays where it was after the first change.
    property point drawnStart
    property point drawnEnd

    function settle() {
        drawnStart = start
        drawnEnd = end
    }

    onStartChanged: Qt.callLater(settle)
    onEndChanged: Qt.callLater(settle)

    readonly property real middle: (drawnStart.x + drawnEnd.x) / 2

    preferredRendererType: Shape.CurveRenderer
    Accessible.ignored: true

    component Curve: ShapePath {
        id: curve

        fillColor: "transparent"
        startX: line.drawnStart.x
        startY: line.drawnStart.y

        PathCubic {
            x: line.drawnEnd.x
            y: line.drawnEnd.y
            control1X: line.middle
            control1Y: line.drawnStart.y
            control2X: line.middle
            control2Y: line.drawnEnd.y
        }
    }
    component Dot: ShapePath {
        id: dot

        property point center

        strokeColor: "transparent"

        PathAngleArc {
            centerX: dot.center.x
            centerY: dot.center.y
            radiusX: Theme.joinDot
            radiusY: Theme.joinDot
            startAngle: 0
            sweepAngle: 360
        }
    }

    Curve {
        strokeColor: line.rimColor
        strokeWidth: Theme.joinRim
    }
    Curve {
        strokeColor: line.color
        strokeWidth: Theme.joinWidth
    }
    Dot {
        center: line.drawnStart
        fillColor: line.startColor
    }
    Dot {
        center: line.drawnEnd
        fillColor: line.color
    }
}
