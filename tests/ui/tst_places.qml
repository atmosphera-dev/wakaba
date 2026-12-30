// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

import "Finder.js" as Finder

// The site records and the settings in the window.
Item {
    id: root

    width: 1440
    height: 900

    Component {
        id: windowComponent

        FakeWindow {
            width: root.width
            height: root.height
        }
    }

    TestCase {
        name: "Places"
        when: windowShown

        property FakeWindow window

        function open(properties) {
            window = createTemporaryObject(windowComponent, root, properties)
            verify(window)
            window.settle()
            waitForPolish(root.Window.window)
        }
        function count(type) {
            return Finder.all(window, (item) => item instanceof type).length
        }
        function named(name) {
            const found = Finder.all(window, (item) => item instanceof FlatButton
                                                       && item.Accessible.name === name)
            verify(found.length > 0, name)
            return found[0]
        }
        function click(name) {
            waitForPolish(root.Window.window)
            mouseClick(named(name))
        }

        function test_records() {
            open({})
            click("Site records")
            compare(count(SiteRecordsPage), 1)
            compare(Finder.all(window, item => item instanceof FlatButton
                               && item.Accessible.name === "Back to Volcanoes").length, 1)
            // No address and no page that could be mistaken for this one.
            compare(count(AddressField) + count(Book), 0)
            compare(count(TabStrip), 1)
            verify(named("Site records").Accessible.selected)
            verify(!named("Settings").Accessible.selected)
            click("Settings")
            compare(count(SiteRecordsPage), 0)
            compare(count(SettingsPage), 1)
            click("Back to Volcanoes")
            compare(count(SettingsPage), 0)
            compare(count(AddressField) + count(Book), 2)
        }

        // The records of a locked profile are not shown, whatever the window is told.
        function test_locked() {
            open({ frame: 4 })
            window.place = PlaceButtons.Place.Records
            compare(count(SiteRecordsPage), 0)
            compare(count(LockPage), 1)
            window.place = PlaceButtons.Place.None
            click("Menu")
            const settings = () => Finder.all(window.T.Overlay.overlay, item => item instanceof MenuEntry
                                              && item.text === "Settings")[0]
            tryVerify(settings)
            waitForPolish(root.Window.window)
            mouseClick(settings())
            tryCompare(window, "place", PlaceButtons.Place.Settings)
            compare(count(SettingsPage), 1)
            compare(count(LockPage) + count(TabStrip) + count(AddressField) + count(Book), 0)
            compare(Finder.all(window, (item) => ["Close personal", "Site records"].includes(item.text)).length, 0)
            click("Back to personal")
            compare(count(LockPage), 1)
        }

        function test_backFromPicker() {
            open({})
            click("Settings")
            click("Pick an icon")
            compare(count(IconPicker), 1)
            click("Back to Volcanoes")
            compare(count(Book), 1)
            click("Settings")
            compare(count(IconPicker), 0)
            compare(count(SettingsPage), 1)
        }

        function test_pickerRows() {
            open({ screen: "picker" })
            const picker = Finder.all(window, item => item instanceof IconPicker)[0]
            const area = Finder.all(picker, item => item instanceof ScrollArea)[0]
            const tiles = Finder.all(picker, item => item instanceof T.Button && item.iconId !== undefined)
            tiles[0].forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Down)
            verify(tiles[10].activeFocus)
            window.width = 900
            tryVerify(() => tiles[6].y > tiles[0].y && tiles[5].y === tiles[0].y)
            keyClick(Qt.Key_Up)
            verify(tiles[4].activeFocus)
            keyClick(Qt.Key_End)
            verify(tiles[49].activeFocus)
            tryVerify(() => Finder.placeIn(tiles[49], area).bottom <= area.height)
            keyClick(Qt.Key_Up)
            verify(tiles[43].activeFocus)
            keyClick(Qt.Key_Home)
            verify(tiles[0].activeFocus)
            tryVerify(() => Finder.placeIn(tiles[0], area).top >= 0)
        }

        function test_picker_data() {
            return [{ tag: "wide", width: 1440, height: 900 },
                    { tag: "narrow", width: 900, height: 600 }]
        }
        function test_picker(data) {
            open({ screen: "picker", width: data.width, height: data.height })
            const picker = Finder.all(window, item => item instanceof IconPicker)[0]
            const area = Finder.all(picker, item => item instanceof ScrollArea)[0]
            const tiles = Finder.all(picker, item => item instanceof T.Button && item.iconId !== undefined)
            compare(tiles.length, 50)
            compare(tiles.filter(tile => tile.y === tiles[0].y).length, data.width === 1440 ? 10 : 6)
            if (data.width === 1440) {
                compare(area.contentLength, area.shownLength)
                for (const tile of tiles) {
                    const box = Finder.placeIn(tile, area)
                    verify(box.top >= 0 && box.bottom <= area.height, tile.label)
                }
            }
            mouseMove(root, 1, 1)
            const tipOf = tile => Array.from(tile.data).find(item => item instanceof Tip)
            for (const tile of tiles)
                tipOf(tile).delay = 0
            for (const tile of tiles) {
                tile.forceActiveFocus(Qt.TabFocusReason)
                const tip = tipOf(tile)
                tryCompare(tip, "visible", true)
                waitForPolish(root.Window.window)
                const box = Finder.placeIn(tip.background, window)
                const own = Finder.placeIn(tile, window)
                verify(tip.contentItem.contentWidth <= tip.contentItem.width + 0.5, tile.label)
                verify(tip.contentItem.contentHeight <= tip.contentItem.height + 0.5, tile.label)
                fuzzyCompare(box.y + box.height / 2, own.y + own.height / 2, 0.51, tile.label)
                verify(box.right <= own.left || box.left >= own.right, tile.label)
                verify(box.left >= 0 && box.right <= window.width, tile.label)
                for (const neighbor of tiles) {
                    const other = Finder.placeIn(neighbor, window)
                    verify(box.right <= other.left || box.left >= other.right
                           || box.bottom <= other.top || box.top >= other.bottom, tile.label)
                }
            }
        }

        function test_levels() {
            open({ screen: "records" })
            const line = Finder.centerY(named("Back to Volcanoes"), window)
            for (const name of ["Close school", "Site records", "Settings"])
                fuzzyCompare(Finder.centerY(named(name), window), line, 0.51, name)
        }

        // Tab reaches every control and comes back.
        function test_tabKey_data() {
            return ["records", "forget", "forget-all", "settings", "global", "global-example"]
                   .map((screen) => ({ tag: screen }))
        }
        function test_tabKey(data) {
            open({ screen: data.tag })
            const wanted = Finder.all(window, (item) => item.activeFocusOnTab && item.enabled)
            wanted[0].forceActiveFocus(Qt.TabFocusReason)
            const reached = []
            for (let i = 0; i < wanted.length; ++i) {
                reached.push(root.Window.activeFocusItem)
                keyClick(Qt.Key_Tab)
            }
            const nameOf = (item) => item.Accessible.name
            for (const item of wanted)
                verify(reached.includes(item), nameOf(item) + " in " + reached.map(nameOf).join())
            compare(root.Window.activeFocusItem, wanted[0])
        }

        function test_noTextIsCutOff_data() {
            const screens = ["records", "forget", "forget-all", "settings", "global", "global-example"]
            const large = screens.map((screen) => ({ tag: screen, screen: screen,
                                                     width: 1440, height: 900 }))
            const small = screens.map((screen) => ({ tag: screen + " small", screen: screen,
                                                     width: 900, height: 560 }))
            return large.concat(small)
        }
        function test_noTextIsCutOff(data) {
            open({ screen: data.screen })
            window.width = data.width
            window.height = data.height
            waitForPolish(root.Window.window)
            const own = Finder.all(window, (item) => item instanceof LeafPane)[0]
            for (const text of Finder.all(own, (item) => item instanceof UiText)) {
                verify(!text.truncated, text.text)
                verify(text.width === 0 || text.contentWidth <= text.width + 1, text.text)
            }
        }
    }
}
