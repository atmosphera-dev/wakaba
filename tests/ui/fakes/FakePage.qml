// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// A still picture of a page, and where its elements are in it. The picture only
// knows the heading at 48 and 76 pixels.
Rectangle {
    id: page

    // volcanoes or night-sky.
    required property string name
    property real headingSize: 48

    signal pointed(int nodeId)

    readonly property bool grown: name === "volcanoes" && headingSize === 76
    readonly property bool dark: name === "night-sky"
    readonly property var boxes: dark ? [
        Qt.rect(0, 0, 0, 0),
        Qt.rect(34, 0, 661.3, 62),
        Qt.rect(34, 89, 600, 50.39),
        Qt.rect(34, 159.39, 661.3, 27),
        Qt.rect(34, 207.39, 661.3, 205),
        Qt.rect(34, 430.39, 661.3, 33.34),
        Qt.rect(34, 472.73, 661.3, 27)
    ] : grown ? [
        Qt.rect(0, 0, 0, 0),
        Qt.rect(34, 0, 586.83, 62),
        Qt.rect(34, 89, 586.83, 159.59),
        Qt.rect(34, 268.59, 586.83, 54),
        Qt.rect(34, 343.59, 586.83, 199.52),
        Qt.rect(34, 561.11, 586.83, 33.34),
        Qt.rect(34, 603.45, 586.83, 54)
    ] : [
        Qt.rect(0, 0, 0, 0),
        Qt.rect(34, 0, 586.83, 62),
        Qt.rect(34, 89, 586.83, 50.39),
        Qt.rect(34, 159.39, 586.83, 54),
        Qt.rect(34, 234.39, 586.83, 199.52),
        Qt.rect(34, 451.91, 586.83, 33.34),
        Qt.rect(34, 494.25, 586.83, 54)
    ]

    // The article's own box is the whole page, which is not pointed at here.
    function boxOf(nodeId: int): rect {
        return boxes[nodeId - 1] ?? Qt.rect(0, 0, 0, 0)
    }
    function nodeAt(point: point): int {
        return boxes.findIndex((box) => point.x >= box.x && point.x < box.x + box.width
                                        && point.y >= box.y && point.y < box.y + box.height) + 1
    }

    color: dark ? "#112648" : "#fffcf5"

    Image {
        source: page.name === "" ? "" : "pictures/" + page.name + (page.grown ? "-76" : "") + ".png"
    }
    HoverHandler {
        onPointChanged: {
            const nodeId = page.nodeAt(point.position)
            if (nodeId > 0)
                page.pointed(nodeId)
        }
    }
}
