// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

import "qrc:/qt/qml/Wakaba/Ui/Geometry.js" as Geometry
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

        function init() {
            root.width = 1440
        }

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
        // One of the two buttons where there is only room for one side.
        function side(name) {
            return Finder.all(part(SideSwitch), (item) => item.Accessible.name === name
                                                    && item.Accessible.role === Accessible.RadioButton)[0]
        }
        function names() {
            return Finder.all(window, (item) => item.activeFocusOnTab)
                         .map(nameOf)
        }

        function test_chrome() {
            open(1)
            for (const id of ["bunny", "open-book"]) {
                window.profilePicture = ProfileIcons.picture(id, 42)
                compare(part(ProfileColumn).color, ProfileIcons.base(id))
                compare(part(ProfileColumn).selectedBorder, ProfileIcons.deep(id))
            }
            window.kind = Theme.WindowKind.NoProfile
            compare(window.base, ProfileIcons.base("no-profile"))
            compare(window.deep, ProfileIcons.deep("no-profile"))
            window.noProfileColor = "sky"
            compare(window.base, Qt.color("#dceffc"))
            window.kind = Theme.WindowKind.Guest
            compare(window.base, ProfileIcons.base("guest"))
            compare(window.deep, ProfileIcons.deep("guest"))
            window.guestColor = "rose"
            compare(window.deep, Qt.color("#962953"))
            window.kind = Theme.WindowKind.Profiles
            window.profileColor = "mint"
            window.profileLocked = true
            compare(part(ProfileColumn).color, Qt.color("#d9f2e8"))
            compare(part(LockPage).actionFill, Qt.color("#11634f"))
        }

        function test_controls_data() {
            const book = ["Hide connector lines", "Page bar", "Fold between page and source", "Source bar", "Source",
                          "Drag font size", "Mix color", "Change color", "+ Add a line"]
            return [
                { tag: "profiles", frame: 1, controls: [
                    "Add profile", "school", "personal", "general", "Lock all",
                    "No profile",
                    "Volcanoes", "Close Volcanoes", "World atlas", "Close World atlas",
                    "Rock types", "Close Rock types", "Loading", "Close Loading", "Add tab",
                    "school: encrypted on disk", "Menu",
                    "Back", "Forward", "Reload", "Address", "Close school", "Site records", "Settings"
                ].concat(book) },
                { tag: "no profile", frame: 5, controls: [
                    "No profile", "school", "personal", "general", "Add profile", "Lock all",
                    "Night sky", "Close Night sky", "Moon phases", "Close Moon phases", "Add tab",
                    "No profile: nothing saved", "Menu", "Back", "Forward", "Reload", "Address", "Settings", "Open", "Dismiss"
                ].concat(book) },
                { tag: "guest", frame: 6, controls: [
                    "Guest", "school", "personal", "general", "Add profile", "Lock all",
                    "New tab", "Close New tab", "Add tab", "Guest: kept until you close this window", "Menu",
                    "Back", "Forward", "Reload", "Address", "Close Guest", "Site records",
                    "Hide connector lines", "Settings",
                    "Fold between page and source"
                ] }
            ]
        }
        function test_controls(data) {
            open(data.frame)
            compare(names().sort(), ["About Wakaba", ...data.controls].sort())
        }

        function test_connectorLines() {
            open(1)
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: "connectorLinesRequested" })
            const button = named("Hide connector lines")
            verify(button.Accessible.checkable)
            verify(button.Accessible.checked)
            compare(button.tip, button.Accessible.name)
            button.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Space)
            compare(spy.count, 1)
            compare(spy.signalArguments[0][0], false)
            verify(window.connectorLines)
            window.connectorLines = false
            compare(named("Show connector lines"), button)
            compare(button.tip, button.Accessible.name)
            verify(!button.Accessible.checked)
            verify(!part(Book).connectorLines)
            mouseClick(button)
            compare(spy.count, 2)
            compare(spy.signalArguments[1][0], true)
            window.sourceClosed = true
            verify(!button.visible)
            window.sourceClosed = false
            verify(button.visible)
            window.hasSettings = false
            verify(!button.visible)
        }

        // Tab reaches every control that is on, and comes back to the first.
        function test_tabKey_data() {
            return [{ tag: "profiles", frame: 2 }, { tag: "locked", frame: 4 },
                    { tag: "source folded", frame: 12 }, { tag: "narrow", frame: 1, width: 900 },
                    { tag: "one side", frame: 1, width: 700 },
                    { tag: "download", frame: 17 },
                    { tag: "no profile", frame: 5 },
                    { tag: "guest", frame: 6 }]
        }
        function test_tabKey(data) {
            root.width = data.width ?? 1440
            open(data.frame)
            const wanted = Finder.all(window, (item) => item.activeFocusOnTab && item.enabled)
            wanted[0].forceActiveFocus(Qt.TabFocusReason)
            const reached = []
            // The pointed element has pieces to edit, which the source goes through itself.
            while (reached.length < 2 * wanted.length && !(reached.length > 0 && wanted[0].activeFocus)) {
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
            window.canReload = false
            for (const name of ["Add tab", "Close Night sky", "Reload"])
                verify(!named(name).enabled, name)
            window.addressEditable = false
            const field = named("Address")
            field.forceActiveFocus()
            keyClick(Qt.Key_X)
            compare(field.text, window.address)
        }

        function test_unavailablePlaces() {
            open(6)
            window.hasRecords = false
            window.hasSettings = false
            verify(!names().includes("Site records"))
            verify(!names().includes("Settings"))
            mouseClick(named("Menu"))
            tryVerify(() => menuTexts().length > 0)
            verify(!menuTexts().includes("Settings"))
            window.toggleMenu()
            tryVerify(() => menuTexts().length === 0)
        }

        function test_lockedControlsUseCapabilities() {
            open(4)
            window.hasSettings = false
            window.canLockAll = false
            verify(!names().includes("Settings"))
            verify(!named("Lock all").enabled)
            verify(names().includes("Menu"))
            window.toggleMenu()
            tryVerify(() => menuTexts().length > 0)
            verify(!menuTexts().includes("Settings"))
            verify(!menuTexts().includes("Password profiles"))
            window.toggleMenu()
            tryVerify(() => menuTexts().length === 0)
            window.canLockAll = true
            verify(named("Lock all").enabled)
            window.hasSettings = true
            keyClick(Qt.Key_F10)
            tryVerify(() => menuTexts().includes("Settings"))
            keyClick(Qt.Key_Escape)
        }

        function test_signals_data() {
            return [
                { tag: "Add profile", name: "addProfileRequested" },
                { tag: "personal", name: "profileChosen", argument: "personal" },
                { tag: "Lock all", name: "lockAllRequested" },
                { tag: "Guest", name: "guestChosen" },
                { tag: "No profile", name: "noProfileChosen" },
                { tag: "Rock types", name: "tabChosen", argument: 3 },
                { tag: "Close World atlas", name: "tabCloseRequested", argument: 2 },
                { tag: "Add tab", name: "newTabRequested" },
                { tag: "school: encrypted on disk", name: "explanationToggled" },
                { tag: "Back", name: "backRequested" },
                { tag: "Reload", name: "reloadRequested" },
                { tag: "Close school", name: "profileCloseRequested" },
                { tag: "Site records", name: "recordsRequested" },
                { tag: "Settings", name: "settingsRequested" }
            ]
        }
        function test_signals(data) {
            open(1)
            window.alternatePlace = data.tag === "Guest"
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

        function test_passwordResultOnLock() {
            open(4)
            const input = named("Password for personal")
            const position = () => Finder.placeIn(input, window).y
            const original = position()
            const result = SettingsPage.PasswordResult
            const old = "Your password was not changed. Use the old one."
            const messages = [
                [result.Done, "Your password was changed. Use the new one."],
                [result.WrongPassword, old],
                [result.Failed, old],
                [result.Unknown, "Wakaba can't tell which password counts. Try the new one first, then the old one."]
            ]
            for (const [value, words] of messages) {
                window.passwordResult = value
                waitForPolish(root.Window.window)
                const notice = Finder.all(window, it => it.Accessible.name === words)
                compare(notice.length, 1)
                compare(notice[0].Accessible.role, Accessible.StaticText)
                const bounds = Finder.placeIn(notice[0], window)
                verify(bounds.y + bounds.height < position())
                verify(input.Accessible.description.includes(words))
            }
            window.passwordResult = result.None
            waitForPolish(root.Window.window)
            compare(position(), original)
            compare(input.Accessible.description, "Password for personal")
            window.passwordResult = result.Unknown
            window.personalLocked = false
            compare(Finder.all(window, it => it.Accessible.name === messages[3][1]).length, 0)
        }

        // Nothing inside the locked profile is visible.
        function test_lockedProfile() {
            open(4)
            const large = Finder.all(part(LockPage), it => it instanceof RoundedPicture)[0]
            const small = named("personal").contentItem
            verify(small.grayscale && !large.grayscale)
            verify(named("personal").selected)
            compare(names().sort(), [
                "About Wakaba",
                "Add profile", "school", "personal", "general", "Lock all",
                "No profile", "Menu", "Password for personal", "Show password",
                "Unlock personal", "Forgot your password?"].sort())
            verify(named("Password for personal").activeFocus)
            compare(Finder.all(window, (item) => item instanceof TabStrip || item instanceof Book
                                                 || item instanceof AddressRow).length, 0)
            const texts = Finder.all(window, (item) => item instanceof UiText)
                                .map((item) => item.text)
            verify(texts.includes("personal: locked, encrypted on disk"))
            compare(texts.filter((text) => text.includes("olcano")), [])
        }

        function test_forgotPassword() {
            open(4)
            window.profileId = "personal-id"
            const deletion = createTemporaryObject(spyComponent, root, { target: window,
                                                     signalName: "deleteRequested" })
            const unlock = createTemporaryObject(spyComponent, root, { target: window,
                                                   signalName: "unlockRequested" })
            keyClick("x")
            const fold = named("Forgot your password?")
            mouseClick(fold)
            waitForPolish(root.Window.window)
            compare(fold.Accessible.description, "Expanded")
            mouseClick(named("Delete profile"))
            waitForPolish(root.Window.window)
            verify(window.managing)
            verify(!names().includes("Password for personal"))
            const input = named("Type personal to confirm")
            verify(input.activeFocus)
            for (const letter of "personal")
                keyClick(letter)
            keyClick(Qt.Key_Return)
            compare(deletion.count, 0)
            mouseClick(named("Delete personal for good"))
            compare(deletion.count, 1)
            compare(Array.from(deletion.signalArguments[0]), ["personal-id", "personal"])
            mouseClick(named("Back to unlock"))
            waitForPolish(root.Window.window)
            verify(!window.managing)
            verify(named("Delete profile").activeFocus)
            verify(!named("Delete profile").visualFocus)
            named("Password for personal").forceActiveFocus()
            keyClick(Qt.Key_Return)
            compare(unlock.count, 0)
            verify(window.personalLocked)
        }

        function test_halfDeleted() {
            open(4)
            window.profileId = "personal-id"
            const deletion = createTemporaryObject(spyComponent, root, { target: window,
                                                     signalName: "deleteRequested" })
            const cancel = createTemporaryObject(spyComponent, root, { target: window,
                                                   signalName: "managementCanceled" })
            window.halfDeleted = true
            waitForPolish(root.Window.window)
            verify(window.managing)
            const retry = named("Delete personal for good")
            verify(retry.enabled && retry.activeFocus)
            verify(!retry.visualFocus)
            verify(retry.Accessible.description.includes("personal"))
            for (const label of ["Password for personal", "Unlock personal", "Forgot your password?",
                                 "Back to unlock", "Cancel", "Type personal to confirm"])
                verify(!names().includes(label), label)
            keyClick(Qt.Key_Escape)
            compare(cancel.count, 0)
            verify(window.managing)
            compare(deletion.count, 0)
            mouseClick(retry)
            compare(deletion.count, 1)
            compare(Array.from(deletion.signalArguments[0]), ["personal-id", "personal"])
            window.managementBusy = true
            verify(!retry.enabled)
            window.managementProblem = "Wakaba couldn't remove a file. Try again."
            window.managementBusy = false
            compare(retry.Accessible.description, window.managementProblem)
            verify(retry.enabled)
            window.halfDeleted = false
            verify(!window.managing)
            verify(named("Password for personal").activeFocus)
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
            compare(spy.count, 1)
            verify(page().checking)
            tryVerify(() => page().refused)
            for (const letter of "meow")
                keyClick(letter)
            keyClick(Qt.Key_Return)
            tryVerify(() => book() && !page())
            compare(spy.count, 2)
            verify(named("personal: encrypted on disk"))
        }

        function test_lockedSettings() {
            open(4)
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: "settingsRequested" })
            chooseInMenu("Settings")
            compare(spy.count, 1)
        }

        function part(type) {
            return Finder.all(window, (item) => item instanceof type)[0]
        }
        // Waits for bindings and layouts after the window got another width.
        function resize(width) {
            root.width = width
            waitForPolish(root.Window.window)
        }

        function test_foldingTheSource_data() {
            return [{ tag: "mouse" }, { tag: "keyboard" }]
        }
        function test_foldingTheSource(data) {
            open(1)
            const press = (control) => {
                if (data.tag === "mouse") {
                    mouseClick(control)
                } else {
                    control.forceActiveFocus(Qt.TabFocusReason)
                    keyClick(Qt.Key_Return)
                }
                waitForPolish(root.Window.window)
            }
            chooseInMenu("Hide the source", data.tag === "keyboard")
            waitForPolish(root.Window.window)
            verify(window.sourceClosed)
            verify(!part(SourcePane) && !part(Spine) && !part(JoiningLine))
            const strip = part(FoldedSource)
            compare(part(PagePane).width, part(Book).width)
            compare(Finder.placeIn(strip, window), Qt.rect(1440 - strip.width, 106, strip.width, 45))
            verify(Finder.all(strip, (item) => item instanceof UiText)
                         .some((item) => item.text === "<h1>How volcanoes form</h1>"))
            // The outline is only there together with the code.
            compare(Finder.all(part(PagePane), (item) => item.border?.width === 2).length, 0)
            // The keyboard stays where the way back is.
            verify(strip.activeFocus)
            compare(strip.visualFocus, data.tag === "keyboard")

            press(strip)
            verify(!window.sourceClosed)
            verify(part(SourcePane) && part(JoiningLine) && !part(FoldedSource))
            verify(Geometry.isInside(root.Window.activeFocusItem, part(SourcePane)))
        }

        function test_longGlimpse() {
            open(12)
            window.glimpse = "<h1>" + "A very long heading ".repeat(20) + "</h1>"
            waitForPolish(root.Window.window)
            const strip = part(FoldedSource)
            verify(strip.width <= part(Book).width * 0.6 + 1)
            const icons = Finder.all(strip, (item) => item instanceof Icon)
            verify(Finder.placeIn(icons[1], strip).x + 20 <= strip.width)
        }

        function test_narrowWindow() {
            open(1)
            resize(1000)
            compare(part(ProfileColumn).width, 68)
            verify(part(SourcePane) && part(PagePane))
            // As long as the book has room for both, both are there, with lines in the source.
            for (const width of [900, 768]) {
                resize(width)
                compare(part(Book).width, width - 68)
                verify(part(SourcePane) && part(PagePane) && part(JoiningLine))
                verify(!part(SideSwitch) && !part(FoldedSource))
                compare(part(PagePane).width, Math.round((width - 68 - 10) * 0.6))
                verify(!part(SourcePane).onlyTags)
            }
            resize(767)
            verify(part(PagePane) && !part(SourcePane) && !part(FoldedSource))
            verify(!window.sourceClosed)
            // Turn over to the source and back.
            for (const data of [{ click: "Source" }, { click: "Page" }, { key: Qt.Key_Right },
                                { key: Qt.Key_Left }]) {
                if (data.click)
                    mouseClick(side(data.click))
                else
                    keyClick(data.key)
                waitForPolish(root.Window.window)
                const now = part(SourcePane) ? "Source" : "Page"
                compare(now, data.click ?? (data.key === Qt.Key_Right ? "Source" : "Page"))
                compare(part(PagePane) !== undefined, now === "Page")
                compare((part(SourcePane) ?? part(PagePane)).width, part(Book).width)
                verify(side(now).made && side(now).activeFocus)
                verify(!side(now === "Page" ? "Source" : "Page").made)
                // In place of the title, which would say the same.
                const titles = Finder.all(part(Book), (item) => item instanceof UiText
                                                                && item.text === now)
                compare(titles.length, 1)
            }
            // With room again both are there.
            resize(1440)
            verify(part(PagePane) && part(SourcePane))
            compare(part(ProfileColumn).width, 68)
        }

        // At the least size of a window everything in the heading still has its place.
        function test_switchInTheSmallestWindow() {
            open(1)
            resize(480)
            mouseClick(side("Source"))
            waitForPolish(root.Window.window)
            const heading = Finder.placeIn(part(SideSwitch), window)
            const undo = Finder.placeIn(named("Undo"), window)
            const hint = Finder.all(part(SourcePane), (item) => item instanceof UiText
                                                          && item.text.startsWith("Edit"))[0]
            verify(hint)
            const words = Finder.placeIn(hint, window)
            compare(hint.truncated, false)
            verify(heading.x + heading.width < words.x)
            verify(words.x + words.width <= undo.x)
            verify(undo.x + undo.width <= 480)
        }

        function test_closedStaysClosed() {
            open(1)
            chooseInMenu("Hide the source")
            resize(900)
            verify(part(FoldedSource))
            resize(700)
            resize(1440)
            verify(!part(SourcePane))
            // Opened in the narrow window, it is open in the wide one.
            resize(700)
            mouseClick(side("Source"))
            resize(1440)
            verify(part(SourcePane) && part(PagePane))
        }

        // Whose page it is can be read when the address is too long for the window.
        function test_addressInASmallWindow() {
            open(1)
            resize(480)
            const field = named("Address") as AddressField
            verify(field.contentWidth > field.width)
            const start = () => field.positionToRectangle(0).x
            compare(start(), 0)
            window.address = "https://skyclub.example/planets/with/many/moons"
            compare(start(), 0)
            // Somebody who types sees the end of it.
            field.forceActiveFocus(Qt.OtherFocusReason)
            keyClick(Qt.Key_End)
            verify(start() < 0)
            root.forceActiveFocus(Qt.OtherFocusReason)
            compare(start(), 0)
        }

        // Nothing loses its name with its text, and hovering tells it.
        function test_namesInANarrowWindow() {
            open(1)
            const wide = names()
            resize(900)
            const inSource = ["Hide connector lines", "Page bar", "Fold between page and source", "Source bar", "Source",
                              "Drag font size", "Mix color", "Change color", "+ Add a line"]
            compare(names().sort(), wide.slice().sort())
            for (const name of ["Close school", "Site records", "Lock all", "Add profile"])
                compare(named(name).tip, name)
            compare(named("No profile").tip, "No profile. Hold Alt for Guest")
            window.alternatePlace = true
            compare(named("Guest").tip, "Guest. Release Alt for No profile")
            window.alternatePlace = false
            resize(700)
            compare(names().sort(), wide.filter((name) => !inSource.includes(name))
                                        .concat("Page").sort())
            compare(named("personal").Accessible.description, "Locked")
        }

        function test_centersInANarrowWindow() {
            open(1)
            resize(900)
            for (const name of ["Add profile", "personal", "general", "Lock all", "No profile"])
                fuzzyCompare(Finder.centerX(named(name), window),
                             Finder.centerX(named("school"), window), 0.51, name)
        }

        // What the source of Wakaba's own pages is, is said beside it.
        function test_ownPages() {
            open(14)
            const kind = () => Finder.all(part(SourcePane), (item) => item instanceof UiText)[1].text
            compare(kind(), "HTML / Wakaba")
            verify(named("Address").activeFocus)
            open(1)
            named("Source bar").forceActiveFocus(Qt.TabFocusReason)
            compare(kind(), "HTML")
        }

        function test_newTab() {
            open(18)
            const texts = Finder.all(window, (item) => item instanceof UiText)
                                .map((item) => item.text)
            for (const text of ["school is unlocked",
                                "Wakaba remembers sites in this profile because you unlocked it.",
                                "Kept on disk, encrypted, for this profile. Each site is forgotten a week after its last visit.",
                                "To forget a site sooner, open Site records."])
                verify(texts.includes(text), text)
            window.hasRecords = false
            verify(!Finder.all(window, (item) => item instanceof UiText && item.visible)
                          .some((item) => item.text === "To forget a site sooner, open Site records."))
        }

        function test_strips() {
            open(17)
            const strip = part(DownloadStrip)
            compare(Finder.placeIn(strip, window), Qt.rect(68, 106, 1372, 57))
            compare(Finder.placeIn(part(Book), window).y, 163)
            mouseClick(named("Save"))
            tryVerify(() => strip.phase === DownloadStrip.Phase.Saved, 10000)
            mouseClick(named("Dismiss"))
            verify(!part(DownloadStrip))
            tryVerify(() => Finder.placeIn(part(Book), window).y === 106)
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
            window.address = "https://skyclub.example/"
            compare(field.text, "https://skyclub.example/")

            // What is being typed stays when the page goes somewhere.
            field.selectAll()
            keyClick("a")
            window.address = "https://fieldbook.example/"
            window.showAddress()
            compare(field.text, "a")
            compare(window.addressDraft(), "a")
            keyClick(Qt.Key_Escape)
            compare(field.text, "https://fieldbook.example/")
            compare(window.addressDraft(), undefined)
            const left = createTemporaryObject(spyComponent, root, { target: window,
                                                                    signalName: "addressLeft" })
            keyClick(Qt.Key_Escape)
            compare(left.count, 1)

            // Entered, but the page is still where it was.
            field.selectAll()
            keyClick("b")
            keyClick(Qt.Key_Return)
            compare(field.text, "b")
            window.showAddress()
            compare(field.text, "https://fieldbook.example/")

            window.putAddressDraft("half an addr")
            compare(field.text, "half an addr")
            window.putAddressDraft(undefined)
            compare(field.text, "https://fieldbook.example/")

            // Undo brings nothing back from the tab before, also if the text is the same there.
            keyClick(Qt.Key_End)
            keyClick("c")
            keyClick(Qt.Key_Backspace)
            compare(field.text, "https://fieldbook.example/")
            verify(field.canUndo)
            window.putAddressDraft(undefined)
            verify(!field.canUndo)
        }

        function test_stop() {
            open(1)
            const stop = createTemporaryObject(spyComponent, root, { target: window,
                                                                    signalName: "stopRequested" })
            const reload = createTemporaryObject(spyComponent, root,
                                                 { target: window, signalName: "reloadRequested" })
            const hasButton = (name) => Finder.all(window, (item) => nameOf(item) === name).length > 0
            window.loading = true
            verify(!hasButton("Reload"))
            mouseClick(named("Stop"))
            compare(stop.count, 1)
            window.loading = false
            verify(!hasButton("Stop"))
            mouseClick(named("Reload"))
            compare(reload.count, 1)
            compare(stop.count, 1)
        }

        function test_explanation() {
            open(5)
            const bar = () => Finder.all(window, (item) => item instanceof InfoBar)[0]
            verify(bar())
            mouseClick(named("No profile: nothing saved"))
            verify(!bar())
            keyClick(Qt.Key_Tab)
            mouseClick(named("No profile: nothing saved"))
            compare(bar().text, "Sites can't store anything here, not even while the tab is open.")
        }

        function test_guestExplanation() {
            open(6)
            mouseClick(named("Guest: kept until you close this window"))
            const bar = Finder.all(window, (item) => item instanceof InfoBar)[0]
            compare(bar.text, "Sites can store things here until you close this window. Then it's all gone.")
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
            level(["Volcanoes", "Close Volcanoes", "Loading", "Add tab", "school: encrypted on disk",
                   "Menu"])
            level(["Back", "Forward", "Reload", "Address", "Close school", "Site records", "Settings"])

            const column = ["school", "personal", "general", "Lock all", "No profile"]
            for (const name of column)
                fuzzyCompare(Finder.centerX(named(name), window),
                             Finder.centerX(named("school"), window), 0.51, name)

            // The brand is level with the tabs.
            const brand = part(BrandMark)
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

        // The menu is at the right end of the top row, over the last button below it.
        function test_menuButton_data() {
            return [{ tag: "wide", frame: 1, width: 1440 }, { tag: "narrow", frame: 1, width: 900 },
                    { tag: "guest", frame: 6, width: 1440 }, { tag: "locked", frame: 4, width: 900 }]
        }
        function test_menuButton(data) {
            root.width = data.width
            open(data.frame)
            const place = Finder.placeIn(named("Menu"), window)
            for (const item of Finder.all(window, item => item.activeFocusOnTab && nameOf(item) !== "Menu"))
                verify(Finder.placeIn(item, window).x < place.x
                       || Finder.placeIn(item, window).y > place.y, nameOf(item))
            if (data.tag !== "locked")
                fuzzyCompare(Finder.centerX(named("Menu"), window),
                             Finder.centerX(named("Settings"), window), 0.51)
        }

        // What the menu of the window has in it.
        function menuTexts() {
            const list = Finder.all(window.T.Overlay.overlay, (item) => item instanceof MenuEntry)
            return list.map((item) => item.text)
        }
        function chooseInMenu(text, byKeyboard) {
            if (byKeyboard)
                window.toggleMenu()
            else
                mouseClick(named("Menu"))
            const entry = () => Finder.all(window.T.Overlay.overlay,
                                           (item) => item instanceof MenuEntry && item.text === text)[0]
            tryVerify(entry)
            waitForPolish(root.Window.window)
            if (byKeyboard) {
                entry().forceActiveFocus(Qt.TabFocusReason)
                keyClick(Qt.Key_Return)
            } else {
                mouseClick(entry())
            }
            tryVerify(() => !entry())
        }

        function test_menuEntries_data() {
            return [
                { tag: "profiles", frame: 1, texts: ["New tab", "New window", "Find in page",
                    "Hide the source", "Settings", "About Wakaba", "Quit"] },
                { tag: "no profile", frame: 5, texts: ["New tab", "New window", "Find in page",
                    "Hide the source", "Settings", "About Wakaba", "Quit"] },
                { tag: "guest", frame: 6, texts: ["New tab", "New window",
                    "Hide the source", "Settings", "About Wakaba", "Quit"] },
                { tag: "locked", frame: 4, texts: ["New window", "Settings", "About Wakaba", "Quit"] },
                { tag: "settings", frame: 1, screen: "settings", texts: ["New tab", "New window",
                    "Settings", "About Wakaba", "Quit"] }
            ]
        }
        function test_menuEntries(data) {
            window = createTemporaryObject(windowComponent, root, { frame: data.frame,
                                                                   screen: data.screen ?? "" })
            window.settle()
            waitForPolish(root.Window.window)
            keyClick(Qt.Key_F10)
            tryVerify(() => menuTexts().length > 0)
            compare(menuTexts(), data.texts)
            window.toggleMenu()
            tryVerify(() => menuTexts().length === 0)
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: "newWindowRequested" })
            keyClick(Qt.Key_N, Qt.ControlModifier)
            compare(spy.count, 1)
        }

        function test_menuSignals_data() {
            return [
                { tag: "New tab", name: "newTabRequested" },
                { tag: "New window", name: "newWindowRequested" },
                { tag: "Find in page", name: "findRequested" },
                { tag: "Settings", name: "settingsRequested" },
                { tag: "About Wakaba", name: "aboutRequested" },
                { tag: "Quit", name: "quitRequested" }
            ]
        }
        function test_menuSignals(data) {
            open(data.frame ?? 1)
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: data.name })
            chooseInMenu(data.tag)
            compare(spy.count, 1)
        }

        function test_pageSize() {
            open(1)
            const requests = []
            window.pageSizeRequested.connect(step => requests.push(step))
            window.pageSizePercent = 150
            verify(!part(PageSizeReset))
            window.canSizePage = true
            const reset = part(PageSizeReset)
            compare(reset.text, "150%")
            verify(part(AddressField).rightPadding > reset.width)
            mouseClick(reset)
            window.pageSizePercent = 100
            verify(!part(PageSizeReset))
            window.toggleMenu()
            const scene = root.Window.window.contentItem
            const button = label => Finder.all(scene, i => i.Accessible.name === label)[0]
            tryVerify(() => !!button("Larger page"))
            waitForPolish(root.Window.window)
            const row = button("Larger page").parent
            mouseClick(button("Larger page"))
            mouseClick(button("Larger page"))
            window.pageSizePercent = 300
            verify(!button("Larger page").enabled)
            mouseClick(button("Smaller page"))
            window.pageSizePercent = 50
            verify(!button("Smaller page").enabled)
            mouseClick(Finder.all(row, i => i instanceof PageSizeReset)[0])
            compare(requests, [0, 1, 1, -1, 0])
            verify(button("Larger page"))
            window.closeMenu()
            window.pageSizePercent = 150
            window.toggleMenu()
            tryVerify(() => !!button("Larger page"))
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Left)
            keyClick(Qt.Key_Right)
            keyClick(Qt.Key_Return)
            compare(requests.slice(5), [-1, 1, 0])
            verify(button("Larger page"))
            window.closeMenu()
            window.canSizePage = false
            window.toggleMenu()
            tryVerify(() => menuTexts().length > 0)
            verify(!button("Larger page"))
            window.closeMenu()
        }

        function test_pageOnly_data() {
            return [{ tag: "spread", width: 1440 }, { tag: "switch", width: 720 }]
        }
        function test_pageOnly(data) {
            root.width = data.width
            open(1)
            window.findOpen = true
            waitForPolish(root.Window.window)
            const page = part(FakePage)
            const before = Finder.placeIn(page, window)
            const changes = createTemporaryObject(spyComponent, root,
                                                   { target: page, signalName: "visibleChanged" })
            page.forceActiveFocus()
            page.z = 9000
            window.fullScreenSite = "films.example"
            window.pageFullScreen = true
            ++window.fullScreenNoticeId
            waitForPolish(root.Window.window)
            compare(Finder.placeIn(page, window), Qt.rect(0, 0, window.width, window.height))
            verify(!part(TopRow) && !part(FindBar) && !part(SourcePane) && !part(SideSwitch))
            const note = part(FullScreenNotice)
            compare(note.Accessible.name, "films.example. Press Escape to leave full screen")
            verify(page.activeFocus)
            tryCompare(note, "visible", false, 7000)
            ++window.fullScreenNoticeId
            verify(note.visible)
            window.pageFullScreen = false
            verify(!note.visible)
            waitForPolish(root.Window.window)
            compare(part(FakePage), page)
            compare(Finder.placeIn(page, window), before)
            compare(changes.count, 0)
            verify(page.activeFocus)
        }

        function test_sourcePosition_data() {
            const cases = []
            for (const place of ["top", "middle", "bottom"]) {
                cases.push({ tag: place + "-edit", place, edit: true })
                cases.push({ tag: place + "-search", place, edit: false })
            }
            return cases
        }
        function test_sourcePosition(data) {
            open(1)
            const source = window.source
            if (data.place !== "top")
                source.addLines(80)
            if (data.place !== "bottom") {
                for (let i = 0; i < 80; ++i)
                    source.addLine(300 + i, 0, [{ kind: "text", text: "Line " + i }])
            }
            waitForPolish(root.Window.window)
            if (data.place === "top")
                window.goToSourcePlace(undefined)
            else if (data.place === "middle")
                window.followSource(3, 0.5)
            else
                window.goToSourcePlace({ nodeId: 3, below: 0, hidden: 0 })
            waitForPolish(root.Window.window)

            const heading = () => Finder.all(part(SourceView),
                item => item instanceof SourceRow && item.nodeId === 3)[0]
            const y = Finder.centerY(heading(), window)
            function checkPosition() {
                waitForPolish(root.Window.window)
                compare(Finder.centerY(heading(), window), y)
                const line = part(JoiningLine)
                tryCompare(line, "drawnEnd", line.end)
                fuzzyCompare(line.mapToItem(window, line.end).y, y, 0.51)
            }
            checkPosition()
            if (data.edit) {
                // The fake delegates the undo stack to the test.
                source.undoWanted.connect(() => {
                    source.startEdit(1003, "", 0)
                    source.edit("How volcanoes form")
                    source.endEdit()
                    source.canUndo = false
                })
                mouseClick(heading(), 116, 12)
                verify(source.editing)
                keyClick("x")
                verify(heading().Accessible.name.includes("x"))
                source.canUndo = true
                checkPosition()
                mouseClick(named("Undo"))
                compare(heading().Accessible.name, "<h1>How volcanoes form</h1>")
                verify(!source.canUndo)
            } else {
                window.findCloseRequested.connect(() => { window.findOpen = false })
                window.findOpen = true
                window.focusFind(Qt.ShortcutFocusReason)
                checkPosition()
                verify(named("Find in page").activeFocus)
                keyClick(Qt.Key_Escape)
                verify(!window.findOpen)
            }
            checkPosition()
        }

        function test_find_data() {
            return [{ tag: "wide", width: 1440 }, { tag: "switch", width: 720 },
                    { tag: "minimum", width: 480 }, { tag: "fold", width: 1440, fold: true }]
        }
        function test_find(data) {
            root.width = data.width
            open(1)
            if (data.fold)
                window.bookRatio = 0
            waitForPolish(root.Window.window)
            const page = part(PagePane)
            const before = Finder.placeIn(part(FakePage), page)
            const line = part(JoiningLine)
            const start = line?.start.y
            const steps = []
            const edits = []
            let closed = false
            window.findEdited.connect(text => { edits.push(text); window.findText = text })
            window.findStepRequested.connect(forward => steps.push(forward))
            window.findCloseRequested.connect(() => { closed = true; window.findOpen = false })
            window.findOpen = true
            window.focusFind(Qt.ShortcutFocusReason)
            waitForPolish(root.Window.window)
            const field = named("Find in page")
            verify(field.activeFocus)
            const top = Finder.placeIn(part(FakePage), page).y
            verify(top >= Theme.paneLabel)
            if (data.tag === "wide") {
                compare(before.y, Theme.spine / 2)
                compare(line.start.y - start, top - before.y)
            }
            const rect = Finder.placeIn(field, page)
            verify(rect.width > 40 && rect.x >= 0)
            verify(Finder.placeIn(named("Close search"), page).right <= page.width)
            if (data.width === 720)
                verify(rect.left > Finder.placeIn(part(SideSwitch), page).right)
            keyClick("a")
            compare(edits, ["a"])
            compare(field.Accessible.description, "")
            window.findCount = 0
            compare(field.Accessible.description, "No matches")
            verify(!named("Next match").enabled)
            window.findCount = 3
            window.findIndex = 2
            compare(field.Accessible.description, "2 of 3")
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Enter, Qt.ShiftModifier)
            mouseClick(named("Next match"))
            mouseClick(named("Previous match"))
            compare(steps, [true, false, true, false])
            window.focusFind(Qt.ShortcutFocusReason)
            compare(field.selectedText, "a")
            window.activeTab = 2
            verify(!field.canUndo)
            window.findText = "another"
            compare(field.text, "another")
            compare(edits, ["a"])
            keyClick(Qt.Key_Escape)
            verify(closed)
            waitForPolish(root.Window.window)
            compare(Finder.placeIn(part(FakePage), page), before)
            compare(field.text, "")
            verify(!field.canUndo)
        }

        function test_sourceInTheMenu_data() {
            return [{ tag: "wide", width: 1440 }, { tag: "one side", width: 700 }]
        }
        function test_sourceInTheMenu(data) {
            root.width = data.width
            open(1)
            for (let round = 0; round < 2; ++round) {
                const shown = part(SourcePane) !== undefined
                chooseInMenu(shown ? "Hide the source" : "Show the source")
                compare(part(SourcePane) !== undefined, !shown)
                // The keyboard is at the way back.
                verify(data.width === 700 ? side(shown ? "Page" : "Source").activeFocus
                     : shown ? part(FoldedSource).activeFocus
                             : Geometry.isInside(root.Window.activeFocusItem, part(SourcePane)))
            }
        }

        function test_brand_data() {
            return [1440, 900, 480].map(width => ({ tag: String(width), width }))
        }
        function test_brand(data) {
            root.width = data.width
            open(6)
            compare(window.width, data.width)
            const mark = part(BrandMark)
            compare(mark.contentItem.status, Image.Ready)
            compare(mark.contentItem.paintedWidth, 32)
            verify(Finder.placeIn(mark, window).right <= 68)
            const row = part(TopRow)
            const words = Finder.all(row, item => item instanceof Brand
                                     || item.text === "Wakaba" || item.Accessible.name === "Wakaba"
                                     || (item instanceof Image && /wordmark|lockup/.test(item.source)))
            compare(words.length, 0)
            const first = Finder.placeIn(part(TabItem), row)
            const menu = Finder.placeIn(named("Menu"), row)
            fuzzyCompare(first.x, row.width - menu.right, 0.51)
            const logo = part(Brand)
            compare(logo.status, Image.Ready)
            compare(logo.Accessible.name, "Wakaba")
        }

        function test_mark_data() {
            return [{ tag: "page", frame: 1 }, { tag: "locked", frame: 4 }]
        }
        function test_mark(data) {
            open(data.frame)
            const mark = named("About Wakaba")
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: "aboutRequested" })
            compare(mark.Accessible.role, Accessible.Button)
            compare(mark.tip, "About Wakaba")
            mouseMove(mark, mark.width / 2, mark.height / 2)
            tryCompare(mark, "hovered", true)
            compare(mark.fill, Theme.card)
            tryVerify(() => Finder.all(root.Window.window.contentItem,
                                       item => item instanceof UiText && item.text === mark.tip).length === 1)
            mouseClick(mark)
            compare(spy.signalArguments[0][0], false)
            const controls = Finder.all(part(ProfileColumn), item => item.activeFocusOnTab)
            compare(controls[0], mark)
            controls[1].forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Backtab)
            verify(mark.activeFocus)
            keyClick(Qt.Key_Tab)
            verify(controls[1].activeFocus)
            keyClick(Qt.Key_Backtab)
            compare(Finder.all(mark, item => item instanceof FocusRing).length, 1)
            for (const key of [Qt.Key_Enter, Qt.Key_Return, Qt.Key_Space])
                keyClick(key)
            compare(spy.count, 4)
            for (let i = 1; i < spy.count; ++i)
                compare(spy.signalArguments[i][0], true)
        }

        function test_noText_isCutOff() {
            for (const frame of [1, 2, 3, 4, 5, 6, 11, 12, 14, 15, 16, 17, 18]) {
                open(frame)
                for (const item of Finder.all(window, (item) => item instanceof UiText)) {
                    const where = frame + ": " + item.text
                    verify(!item.truncated, where)
                    verify(item.width === 0 || item.contentWidth <= item.width + 1, where)
                    verify(item.text === "" || item.contentHeight > 0 && item.height > 0, where)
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
