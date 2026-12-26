// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// A still picture of a page, and where its elements are in it. Of the volcanoes
// there are pictures for a few widths, for a larger and for a red heading.
Rectangle {
    id: page

    // See fakePage().
    required property string name
    property real headingSize: 48
    property color headingColor: "#263653"

    signal pointed(int nodeId)

    readonly property bool dark: name === "night-sky"
    readonly property string picture: {
        if (name !== "volcanoes")
            return name
        if (headingSize === 76)
            return "volcanoes-76"
        if (Qt.colorEqual(headingColor, "#ac3653"))
            return "volcanoes-red"
        return width > 1000 ? "volcanoes-wide" : width > 760 ? "volcanoes-narrow" : "volcanoes"
    }
    // From the second element on: left, top, width and height. The first one, the
    // article, is the whole page and is not pointed at here.
    readonly property var places: ({
        "volcanoes": [[34, 0, 586.83, 62], [34, 89, 586.83, 50.39], [34, 159.39, 586.83, 54],
                      [34, 234.39, 586.83, 199.52], [34, 451.91, 586.83, 33.34],
                      [34, 494.25, 586.83, 54]],
        "volcanoes-76": [[34, 0, 586.83, 62], [34, 89, 586.83, 159.59], [34, 268.59, 586.83, 54],
                         [34, 343.59, 586.83, 199.52], [34, 561.11, 586.83, 33.34],
                         [34, 603.45, 586.83, 54]],
        "volcanoes-wide": [[206, 0, 882, 62], [206, 89, 600, 50.39], [206, 159.39, 882, 54],
                           [206, 234.39, 882, 299.88], [206, 552.27, 882, 33.34],
                           [206, 594.61, 882, 27]],
        "volcanoes-narrow": [[60, 0, 712, 62], [60, 89, 600, 50.39], [60, 159.39, 712, 54],
                             [60, 234.39, 712, 242.08], [60, 494.47, 712, 33.34],
                             [60, 536.81, 712, 54]],
        "night-sky": [[34, 0, 661.3, 62], [34, 89, 600, 50.39], [34, 159.39, 661.3, 27],
                      [34, 207.39, 661.3, 205], [34, 430.39, 661.3, 33.34],
                      [34, 472.73, 661.3, 27]],
        "not-an-address": [[34, 0, 586.83, 62], [34, 89, 586.83, 50.39], [34, 159.39, 586.83, 27],
                           [34, 212.39, 586.83, 30.39], [34, 268.78, 586.83, 54],
                           [34, 341.78, 586.83, 27]],
        "no-such-place": [[34, 0, 586.83, 62], [34, 89, 586.83, 50.39], [34, 159.39, 586.83, 27],
                          [34, 205.39, 586.83, 27]],
        "stopped": [[34, 0, 586.83, 62], [34, 89, 586.83, 50.39], [34, 159.39, 586.83, 27],
                    [34, 205.39, 101, 42]]
    })
    readonly property var boxes: places[picture === "volcanoes-red" ? "volcanoes" : picture] ?? []

    function boxOf(nodeId: int): rect {
        const box = boxes[nodeId - 2]
        return box ? Qt.rect(box[0], box[1], box[2], box[3]) : Qt.rect(0, 0, 0, 0)
    }
    // 0 when there is none.
    function nodeAt(point: point): int {
        const found = boxes.findIndex((box) => point.x >= box[0] && point.x < box[0] + box[2]
                                               && point.y >= box[1] && point.y < box[1] + box[3])
        return found < 0 ? 0 : found + 2
    }

    color: dark ? "#112648" : "#fffcf5"

    Image {
        source: page.name === "" ? "" : "pictures/" + page.picture + ".png"
    }
    HoverHandler {
        onPointChanged: {
            const nodeId = page.nodeAt(point.position)
            if (nodeId > 0)
                page.pointed(nodeId)
        }
    }
}
