// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes

// Cut the lock out of its light rim so the picture shows through the ink.
Shape {
    id: mark

    readonly property string lockPath: "M5 11V8a6 6 0 0 1 12 0v3Q20 11 20 14V21Q20 24 17 24H5Q2 24 2 21V14Q2 11 5 11Z"
            + "M8 11V8a3 3 0 0 1 6 0v3Z"
            + "M10 18a2.2 2.2 0 1 1 2 0v2a1 1 0 0 1 -2 0Z"

    width: 22
    height: 26
    preferredRendererType: Shape.CurveRenderer
    Accessible.ignored: true

    ShapePath {
        strokeWidth: -1
        fillColor: Qt.rgba(1, 1, 1, 0.94)
        fillRule: ShapePath.OddEvenFill
        PathSvg {
            path: "M3 9V8a8 8 0 0 1 16 0v1Q22 10 22 14V21Q22 26 17 26H5Q0 26 0 21V14Q0 10 3 9Z"
                + mark.lockPath
        }
    }
    ShapePath {
        strokeWidth: -1
        fillColor: Qt.rgba(0, 0, 0, Theme.lockOpacity)
        fillRule: ShapePath.OddEvenFill
        PathSvg { path: mark.lockPath }
    }
}
