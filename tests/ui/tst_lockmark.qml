// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Grid {
    id: sheet

    columns: 9
    spacing: 8
    width: implicitWidth
    height: implicitHeight

    component Pair: Row {
        id: pair

        required property string label
        required property url picture
        readonly property var chrome: ProfileIcons.chrome("open-book", picture)
        readonly property Image input: Image { visible: false; source: pair.picture }

        Repeater {
            model: 2
            Rectangle {
                required property int index
                width: button.width
                height: button.height
                color: pair.chrome.base
                ProfileButton {
                    id: button
                    handle: pair.label
                    picture: pair.picture
                    locked: true
                    lockProgress: ProfileButton.LockProgress.Done
                    selected: parent.index === 1
                    selectedBorder: pair.chrome.deep
                }
            }
        }
    }
    Repeater {
        id: catalogue
        model: ProfileIcons
        Pair {
            required property string iconId
            picture: ProfileIcons.picture(iconId, 42)
        }
    }
    Pair { label: "Figure"; picture: "qrc:/wakaba/profiles/default.png" }
    Pair {
        id: white
        label: "White"
        picture: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABAQAAAAA3bvkkAAAACklEQVQI12NoAAAAggCB3UNq9AAAAABJRU5ErkJggg=="
    }
    Pair {
        label: "Black"
        picture: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABAQAAAAA3bvkkAAAACklEQVQI12NgAAAAAgAB4iG8MwAAAABJRU5ErkJggg=="
    }
    Pair { label: "Gravel"; picture: Qt.resolvedUrl("gravel.png") }

    TestCase {
        name: "LockMark"
        when: windowShown

        function linear(c) {
            return c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4)
        }
        function luminance(color) {
            return 0.2126 * linear(color.r) + 0.7152 * linear(color.g) + 0.0722 * linear(color.b)
        }

        // Compare actual ink with the neighboring light rim, not the average
        // picture color. Stay inside straight edges to avoid antialiasing.
        function pixel(image, mark, x, y) {
            const origin = mark.mapToItem(sheet, 0, 0)
            const scale = image.width / sheet.width
            return image.pixel(Math.floor((origin.x + x + 0.5) * scale),
                               Math.floor((origin.y + y + 0.5) * scale))
        }
        function contrast(image, mark) {
            function light(x, y) {
                return luminance(pixel(image, mark, x, y)) + 0.05
            }
            let minimum = Infinity
            for (let y = 14; y <= 20; ++y) {
                minimum = Math.min(minimum, light(1, y) / light(3, y),
                                   light(20, y) / light(18, y))
            }
            for (let x = 5; x <= 16; ++x)
                minimum = Math.min(minimum, light(x, 24) / light(x, 22))
            for (let y = 8; y <= 10; ++y) {
                minimum = Math.min(minimum, light(4, y) / light(6, y),
                                   light(17, y) / light(15, y))
            }
            return Math.min(minimum, light(11, 1) / light(11, 3),
                            light(11, 16) / light(7, 16))
        }

        function test_lockedPictures() {
            waitForPolish(sheet.Window.window)
            const image = grabImage(sheet)
            const pairs = Array.from(sheet.children).filter(child => child instanceof Pair)
            verify(catalogue.count >= 50)
            compare(pairs.length, catalogue.count + 4)
            let worst = Infinity
            let name = ""
            for (const pair of pairs) {
                compare(pair.input.status, Image.Ready, pair.label)
                const tiles = Finder.all(pair, item => item instanceof ProfileButton)
                compare(tiles.length, 2)
                for (const [index, tile] of tiles.entries()) {
                    compare(tile.selected, index === 1)
                    compare(tile.contentItem.width, 42)
                    for (let x = 5; x < 37; x += 4) {
                        const color = pixel(image, tile.contentItem, x, 12)
                        // The picture is neutral; the bar shows through it.
                        const base = pair.chrome.base
                        fuzzyCompare(color.r - color.g, 0.22 * (base.r - base.g), 0.01, pair.label)
                        fuzzyCompare(color.g - color.b, 0.22 * (base.g - base.b), 0.01, pair.label)
                    }
                    const marks = Finder.all(tile, item => item instanceof ProfileLock)
                    compare(marks.length, 1)
                    // The lock keeps its own opacity over the softened picture.
                    if (pair === white && !tile.selected)
                        fuzzyCompare(pixel(image, marks[0], 7, 16).r,
                                     pixel(image, tile.contentItem, 12, 12).r / 2, 0.01)
                    const ratio = contrast(image, marks[0])
                    verify(Number.isFinite(ratio), pair.label)
                    if (ratio < worst) {
                        worst = ratio
                        name = pair.label + (tile.selected ? " selected" : "")
                    }
                }
            }
            verify(worst >= 3, name + ": " + worst)
        }
    }
}
