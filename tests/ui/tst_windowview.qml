// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 1440
    height: 900

    Component {
        id: windowComponent

        FakeWindow {
            anchors.fill: parent
        }
    }
    Component {
        id: spyComponent

        SignalSpy {}
    }

    TestCase {
        name: "WindowView"
        when: windowShown

        property FakeWindow window

        function open(frame) {
            window = createTemporaryObject(windowComponent, root, { frame: frame })
            verify(window)
            window.settle()
            waitForPolish(root.Window.window)
        }
        // A password field has no name, only a description.
        function nameOf(item) {
            return item.Accessible.name || item.Accessible.description
        }
        function named(name) {
            const found = Finder.all(window, (item) => nameOf(item) === name
                                                       && item.activeFocusOnTab)
            compare(found.length, 1, name)
            return found[0]
        }
        function names() {
            return Finder.all(window, (item) => item.activeFocusOnTab)
                         .map(nameOf)
        }

        function test_controls_data() {
            const book = ["Fold between page and source", "Close source", "Source",
                          "Drag font size"]
            return [
                { tag: "profiles", frame: 1, controls: [
                    "Add profile", "school", "personal", "general", "Lock all",
                    "New guest window", "New no-profile window",
                    "Volcanoes", "Close Volcanoes", "World atlas", "Close World atlas",
                    "Rock types", "Close Rock types", "Loading", "Close Loading", "Add tab",
                    "school: encrypted on disk",
                    "Back", "Forward", "Reload", "Address", "Lock", "Site records", "Settings"
                ].concat(book) },
                { tag: "no profile", frame: 5, controls: [
                    "Night sky", "Close Night sky", "Moon phases", "Close Moon phases", "Add tab",
                    "No profile", "Back", "Forward", "Reload", "Address", "Open", "Dismiss"
                ].concat(book) },
                { tag: "guest", frame: 6, controls: [
                    "New tab", "Close New tab", "Add tab", "Guest",
                    "Back", "Forward", "Reload", "Address", "Site records", "Settings",
                    "Fold between page and source", "Close source"
                ] }
            ]
        }
        function test_controls(data) {
            open(data.frame)
            compare(names().sort(), data.controls.sort())
        }

        // Tab reaches every control that is on, and comes back to the first.
        function test_tabKey_data() {
            return [{ tag: "profiles", frame: 2 }, { tag: "locked", frame: 4 },
                    { tag: "no profile", frame: 5 },
                    { tag: "guest", frame: 6 }]
        }
        function test_tabKey(data) {
            open(data.frame)
            const wanted = Finder.all(window, (item) => item.activeFocusOnTab && item.enabled)
            wanted[0].forceActiveFocus(Qt.TabFocusReason)
            const reached = []
            for (let i = 0; i < wanted.length; ++i) {
                verify(nameOf(root.Window.activeFocusItem) !== "")
                // In the source the focus is on a line.
                const item = wanted.find((item) => item.activeFocus)
                verify(item)
                reached.push(item)
                keyClick(Qt.Key_Tab)
            }
            for (const item of wanted)
                verify(reached.includes(item),
                       nameOf(item) + " in " + reached.map(nameOf).join())
            compare(root.Window.activeFocusItem, reached[0])
        }

        function test_controlsThatAreOff() {
            open(5)
            window.canAddTabs = false
            window.canCloseTabs = false
            window.canCloseSource = false
            window.canReload = false
            for (const name of ["Add tab", "Close Night sky", "Close source", "Reload"])
                verify(!named(name).enabled, name)
            window.addressEditable = false
            const field = named("Address")
            field.forceActiveFocus()
            keyClick(Qt.Key_X)
            compare(field.text, window.address)
        }

        function test_signals_data() {
            return [
                { tag: "Add profile", name: "addProfileRequested" },
                { tag: "personal", name: "profileChosen", argument: "personal" },
                { tag: "Lock all", name: "lockAllRequested" },
                { tag: "New guest window", name: "guestWindowRequested" },
                { tag: "New no-profile window", name: "noProfileWindowRequested" },
                { tag: "Rock types", name: "tabChosen", argument: 3 },
                { tag: "Close World atlas", name: "tabCloseRequested", argument: 2 },
                { tag: "Add tab", name: "newTabRequested" },
                { tag: "school: encrypted on disk", name: "explanationToggled" },
                { tag: "Back", name: "backRequested" },
                { tag: "Reload", name: "reloadRequested" },
                { tag: "Lock", name: "lockRequested" },
                { tag: "Site records", name: "recordsRequested" },
                { tag: "Settings", name: "settingsRequested" },
                { tag: "Close source", name: "closeSourceRequested" }
            ]
        }
        function test_signals(data) {
            open(1)
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: data.name })
            const control = named(data.tag)
            mouseClick(control)
            compare(spy.count, 1)
            control.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Space)
            keyClick(Qt.Key_Return)
            compare(spy.count, 3)
            if (data.argument !== undefined)
                compare(spy.signalArguments[0][0], data.argument)
        }

        // A locked profile shows nothing but the way to unlock it.
        function test_lockedProfile() {
            open(4)
            compare(names().sort(), [
                "Add profile", "school", "personal", "general", "Lock all", "New guest window",
                "New no-profile window", "Settings", "Password for personal", "Show password",
                "Unlock personal"].sort())
            verify(named("Password for personal").activeFocus)
            compare(Finder.all(window, (item) => item instanceof TabStrip || item instanceof Book
                                                 || item instanceof AddressRow).length, 0)
            const texts = Finder.all(window, (item) => item instanceof UiText)
                                .map((item) => item.text)
            verify(texts.includes("personal: locked"))
            compare(texts.filter((text) => text.includes("olcano")), [])
        }

        function test_choosingAndUnlocking() {
            open(1)
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: "unlockRequested" })
            const page = () => Finder.all(window, (item) => item instanceof LockPage)[0]
            const book = () => Finder.all(window, (item) => item instanceof Book)[0]
            verify(book() && !page())
            mouseClick(named("personal"))
            verify(page() && !book())
            mouseClick(named("general"))
            verify(book() && !page())

            named("personal").forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            verify(page())
            // The keyboard is ready to type the password.
            keyClick("x")
            keyClick(Qt.Key_Return)
            compare(spy.signalArguments[0][0], "x")
            verify(page().checking)
            tryVerify(() => page().refused)
            for (const letter of "meow")
                keyClick(letter)
            keyClick(Qt.Key_Return)
            tryVerify(() => book() && !page())
            compare(spy.signalArguments[1][0], "meow")
            verify(named("personal: encrypted on disk"))
        }

        function test_lockedSettings() {
            open(4)
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: "settingsRequested" })
            mouseClick(named("Settings"))
            compare(spy.count, 1)
        }

        function test_offControl() {
            open(1)
            verify(!named("Forward").enabled)
            verify(named("Back").enabled)
        }

        function test_address() {
            open(1)
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: "addressEntered" })
            const field = named("Address") as AddressField
            compare(field.text, "https://fieldbook.example/earth/volcanoes")
            mouseClick(field)
            field.selectAll()
            for (const letter of "moon")
                keyClick(letter)
            keyClick(Qt.Key_Return)
            compare(spy.signalArguments[0][0], "moon")
            keyClick(Qt.Key_Escape)
            compare(field.text, "https://fieldbook.example/earth/volcanoes")
            keyClick("a")
            window.address = "https://skyclub.example/"
            compare(field.text, "https://skyclub.example/")
        }

        function test_explanation() {
            open(5)
            const bar = () => Finder.all(window, (item) => item instanceof InfoBar)[0]
            verify(bar())
            mouseClick(named("No profile"))
            verify(!bar())
            keyClick(Qt.Key_Tab)
            mouseClick(named("No profile"))
            compare(bar().text, "Nothing about the sites you visit is kept, not even until you close the tab")
        }

        function test_popupNotice() {
            open(5)
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: "popupOpenRequested" })
            mouseClick(named("Open"))
            compare(spy.count, 1)
            mouseClick(named("Dismiss"))
            verify(!names().includes("Dismiss"))
        }

        // Things in one row share a center line, things in one column a middle.
        function test_centers() {
            open(1)
            const level = (list) => {
                const lines = list.map((name) => Finder.centerY(named(name), window))
                for (const line of lines)
                    fuzzyCompare(line, lines[0], 0.51, list.join())
            }
            level(["Volcanoes", "Close Volcanoes", "Loading", "Add tab", "school: encrypted on disk"])
            level(["Back", "Forward", "Reload", "Address", "Lock", "Site records", "Settings"])

            const column = ["school", "personal", "general", "Lock all", "New guest window",
                            "New no-profile window"]
            for (const name of column)
                fuzzyCompare(Finder.centerX(named(name), window),
                             Finder.centerX(named("school"), window), 0.51, name)

            // The brand is level with the tabs.
            const brand = Finder.all(window, (item) => item instanceof Brand)[0]
            fuzzyCompare(Finder.centerY(brand, window), Finder.centerY(named("Volcanoes"), window),
                         0.51)

            // What is in a button is in its middle.
            for (const name of names()) {
                const button = named(name) as FlatButton
                if (!button)
                    continue
                const icons = Finder.all(button, (item) => item instanceof Icon)
                for (const icon of icons)
                    if (!button.stacked)
                        fuzzyCompare(Finder.centerY(icon, button), button.height / 2, 0.51, name)
            }
        }

        // The brand stands above the profiles, or beside the tabs without them.
        function test_brand() {
            open(1)
            const brand = () => Finder.placeIn(Finder.all(window, (item) => item instanceof Brand)[0],
                                               window)
            verify(brand().x + brand().width <= 146)
            open(6)
            verify(brand().x + brand().width <= Finder.placeIn(named("New tab"), window).x)
        }

        function test_noText_isCutOff() {
            for (const frame of [1, 2, 3, 4, 5, 6]) {
                open(frame)
                for (const item of Finder.all(window, (item) => item instanceof UiText)) {
                    verify(!item.truncated, item.text)
                    verify(item.width === 0 || item.contentWidth <= item.width + 1, item.text)
                    verify(item.text === "" || item.contentHeight > 0 && item.height > 0, item.text)
                }
            }
        }

        // A picked size shows in the page's outline, the HTML and the CSS.
        function test_changedSize() {
            open(1)
            const line = () => Finder.all(window, (item) => item instanceof JoiningLine)[0]
            const start = line().start.y
            const number = Finder.all(window, (item) => item instanceof NumberScrubber)[0]
            mouseDrag(number, 5, 10, 28, 0)
            compare(number.value, 76)
            compare(window.source.data(window.source.index(2, 0), Qt.UserRole + 3)[1].text,
                    " style=\"font-size: 76px;\"")
            verify(line().start.y > start)
            waitForPolish(root.Window.window)
            mouseClick(named("Undo font size"))
            compare(number.value, 48)
            compare(line().start.y, start)
        }
    }
}
