// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import QtTest
import Wakaba.Ui
import Wakaba.Fakes

import "Finder.js" as Finder

// Complete window surfaces: input, clipping ancestors and the consuming model.
Item {
    id: root
    width: 900
    height: 560

    Component { id: browserComponent; FakeWindow { anchors.fill: parent } }
    Component { id: profilesComponent; FakeShell { anchors.fill: parent } }
    Component { id: setupComponent; FakeSetup { anchors.fill: parent } }
    Component { id: questionComponent; QuestionCard { anchors.fill: parent } }
    Component {
        id: downloadComponent
        DownloadStrip {
            width: parent ? parent.width : 0
            fileName: "another.pdf"
            folders: ["~/Downloads", "~/Documents"]
            size: 1234
        }
    }
    Component { id: spyComponent; SignalSpy {} }
    // Takes the focus when it is pressed, as a page does.
    Component {
        id: pressedComponent
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            onPressed: forceActiveFocus(Qt.MouseFocusReason)
        }
    }

    TestCase {
        name: "Compact"
        when: windowShown
        property Item surface

        function init() {
            failOnWarning(/Binding loop detected/)
        }

        function sizes() {
            return [
                { tag: "480x320", width: 480, height: 320 },
                { tag: "628x370", width: 628, height: 370 },
                { tag: "900x560", width: 900, height: 560 }
            ]
        }
        function open(component, data, properties) {
            root.width = data.width
            root.height = data.height
            root.Window.window.width = data.width
            root.Window.window.height = data.height
            tryCompare(root.Window.window, "width", data.width)
            tryCompare(root.Window.window, "height", data.height)
            surface = createTemporaryObject(component, root, properties ?? {})
            verify(surface)
            waitForPolish(root.Window.window)
            compare(surface.width, data.width)
            compare(surface.height, data.height)
            return surface
        }
        function resize(data) {
            root.width = data.width
            root.height = data.height
            root.Window.window.width = data.width
            root.Window.window.height = data.height
            tryCompare(root.Window.window, "width", data.width)
            tryCompare(root.Window.window, "height", data.height)
            waitForPolish(root.Window.window)
            compare(surface.width, data.width)
            compare(surface.height, data.height)
        }
        function all(test) { return Finder.all(surface, test) }
        function named(name) {
            let found = all(item => item instanceof T.AbstractButton
                                   && item.Accessible.name === name)
            if (name === "Close" && found.length > 1)
                found = Finder.all(all(item => item instanceof QuestionCard)[0],
                                   item => item instanceof T.AbstractButton && item.Accessible.name === name)
            if (found.length > 1)
                found = found.filter(item => item instanceof LeafButton)
            if (found.length > 1) {
                const questions = all(item => item instanceof ForgetQuestion)
                const answers = []
                for (const question of questions)
                    answers.push(...Finder.all(question, item => item instanceof T.AbstractButton
                                              && item.Accessible.name === name))
                if (answers.length)
                    found = answers
            }
            compare(found.length, 1, name)
            return found[0]
        }
        function contains(outer, inner) {
            return inner.width > 0 && inner.height > 0
                && inner.x >= outer.x - 0.51 && inner.y >= outer.y - 0.51
                && inner.x + inner.width <= outer.x + outer.width + 0.51
                && inner.y + inner.height <= outer.y + outer.height + 0.51
        }
        function shown(item) {
            if (!item)
                return false
            const box = Finder.placeIn(item, root)
            if (!contains(Qt.rect(0, 0, root.width, root.height), box))
                return false
            for (let parent = item.parent; parent; parent = parent.parent) {
                if (parent.clip && !contains(Finder.placeIn(parent, root), box))
                    return false
            }
            return true
        }
        function description(item) {
            const clips = []
            for (let parent = item.parent; parent; parent = parent.parent)
                if (parent.clip)
                    clips.push(String(parent) + ": " + JSON.stringify(Finder.placeIn(parent, root)))
            return item.Accessible.name + " " + JSON.stringify(Finder.placeIn(item, root))
                + " clips " + clips.join("; ")
        }
        function visibleControl(item) {
            tryVerify(() => shown(item), 5000, description(item))
        }
        // Reach by real keyboard navigation, not scroll offsets or focus writes.
        function reachWithKey(item, key) {
            // Round once. The source is one item, but has a stop for each piece that can be edited.
            const seen = new Set()
            let last = null
            for (let pieces = 0; !item.activeFocus && pieces < 20;) {
                const now = root.Window.activeFocusItem
                if (now === last)
                    ++pieces
                else if (seen.has(now))
                    break
                else
                    pieces = 0
                seen.add(now)
                last = now
                keyClick(key)
            }
            verify(item.activeFocus, "Keyboard reaches " + item.Accessible.name)
            visibleControl(item)
        }
        function reach(item) { reachWithKey(item, Qt.Key_Tab) }
        function click(name) {
            const item = named(name)
            reach(item)
            mouseClick(item)
            waitForPolish(root.Window.window)
        }
        function type(text) {
            for (const letter of text)
                keyClick(letter)
        }
        function walk() {
            // What is new has its place only then.
            waitForPolish(root.Window.window)
            const wanted = all(item => item.activeFocusOnTab && item.enabled)
            verify(wanted.length > 0)
            for (const item of wanted)
                reach(item)
            for (let i = wanted.length - 1; i >= 0; --i) {
                reachWithKey(wanted[i], Qt.Key_Backtab)
            }
            verifySiblings()
        }
        function verifySiblings() {
            waitForPolish(root.Window.window)
            for (const layout of all(item => item instanceof RowLayout || item instanceof ColumnLayout
                                            || item instanceof GridLayout)) {
                const children = [...layout.children].filter(item => item.visible
                            && item.width > 0 && item.height > 0 && !(item instanceof Repeater))
                for (let index = 0; index < children.length; ++index)
                    for (let other = index + 1; other < children.length; ++other)
                        disjoint(children[index], children[other])
            }
        }
        function disjoint(first, second) {
            const a = Finder.placeIn(first, root)
            const b = Finder.placeIn(second, root)
            verify(a.x + a.width <= b.x + 0.51 || b.x + b.width <= a.x + 0.51
                   || a.y + a.height <= b.y + 0.51 || b.y + b.height <= a.y + 0.51,
                   description(first) + " overlaps " + description(second))
        }
        function answers(safe, confirm) {
            waitForPolish(root.Window.window)
            reach(named(safe))
            visibleControl(named(confirm))
            disjoint(named(safe), named(confirm))
        }
        function spy(target, signal) {
            return createTemporaryObject(spyComponent, root, { target: target, signalName: signal })
        }

        function test_browser_data() {
            const rows = []
            for (const data of sizes()) {
                for (const frame of [1, 4, 5, 6, 12, 18])
                    rows.push({ tag: data.tag + "-" + frame, width: data.width,
                                height: data.height, frame: frame })
            }
            return rows
        }
        function test_resizeHistory_data() {
            return [{ tag: "create" }, { tag: "settings" }, { tag: "records" }]
        }
        function test_resizeHistory(data) {
            const forward = [sizes()[0], sizes()[2], sizes()[1], sizes()[0]]
            const path = forward.concat([...forward].reverse())
            open(data.tag === "create" ? profilesComponent : browserComponent, path[0],
                 data.tag === "create" ? {} : { screen: data.tag })
            if (data.tag === "create")
                click("Create a profile")
            else
                surface.settle()
            const previous = {}
            for (const size of path) {
                resize(size)
                walk()
                const panel = all(item => item instanceof LeafPane)[0]
                const area = Finder.all(panel, item => item instanceof ScrollArea || item instanceof ListView)[0]
                const minima = [panel.minimumWidth, area.width, area.contentLength ?? area.contentHeight]
                if (previous[size.tag]) {
                    for (let index = 0; index < minima.length; ++index)
                        fuzzyCompare(minima[index], previous[size.tag][index], 0.01,
                                     data.tag + " intrinsic minimum after resize at " + size.tag)
                } else {
                    previous[size.tag] = minima
                }
            }
        }
        function test_statusBesideTabs() {
            open(browserComponent, { width: 900, height: 600 }, { frame: 1 })
            const status = named("school: encrypted on disk")
            const add = named("Add tab")
            visibleControl(add)
            disjoint(add, status)
            for (const text of Finder.all(status, item => item instanceof UiText))
                verify(!text.truncated, text.text)
        }
        function test_browser(data) {
            open(browserComponent, data, { frame: data.frame })
            surface.settle()
            walk()
            const menu = named("Menu")
            reach(menu)
            mouseClick(menu)
            keyClick(Qt.Key_Escape)
            if (data.frame === 4) {
                const password = all(item => item instanceof PasswordInput)[0]
                reach(password)
                type("wrong")
                keyClick(Qt.Key_Return)
                tryCompare(surface, "unlockAttempt", LockPage.Attempt.Refused)
                walk()
                reach(password)
                type("meow")
                keyClick(Qt.Key_Return)
                tryCompare(surface, "personalLocked", false)
            }
        }
        function test_passwordWarning_data() {
            return test_pageActions_data().concat(sizes(), { tag: "smallest-high", width: 480, height: 900 })
        }
        function test_passwordWarning(data) {
            open(profilesComponent, data, { creating: true })
            const box = all(item => item instanceof T.CheckBox)[0]
            const warning = Finder.all(box, item => item instanceof LeafText)[0]
            verify(warning)
            const form = all(item => item instanceof CreateProfilePage)[0]
            const area = Finder.all(form, item => item instanceof ScrollArea)[0]
            const fields = all(item => item instanceof PasswordField)
            compare(fields.length, 2)
            if (data.height === 900) {
                compare(area.offset, 0)
                verify(shown(box), description(box))
                if (data.width === 1440)
                    compare(area.contentLength, area.shownLength)
            }
            verify(Finder.placeIn(box, form).bottom <= Finder.placeIn(fields[0], form).top)
            click("Create profile")
            verify(box.activeFocus)
            const problem = all(item => item instanceof ProblemText)[0]
            tryVerify(() => shown(box) && shown(warning) && shown(problem), 5000, description(box))
            compare(problem.text, "Please read this first")
            verify(!problem.truncated)
            verify(problem.contentWidth <= problem.width, "not cut off")
            compare(problem.height, problem.lineCount * problem.lineHeight)
        }

        function theOne(type) { return all(item => item instanceof type)[0] }
        // Each message of each form, and how it comes and goes.
        function test_messagesKeepTheFocusInSight_data() {
            const forms = {
                create: () => theOne(CreateProfilePage), picker: () => theOne(IconPicker),
                window: () => surface, settings: () => surface.settingsPage
            }
            const row = (form, name, on, off, properties) => ({
                tag: form + "-" + name, page: forms[form], name: name, on: on, off: off,
                properties: properties
            })
            const creating = { creating: true }
            return [
                row("create", "handleProblem", CreateProfilePage.HandleProblem.TooLong,
                    CreateProfilePage.HandleProblem.None, creating),
                row("create", "pictureProblem", CreateProfilePage.PictureProblem.TooLarge,
                    CreateProfilePage.PictureProblem.None, creating),
                row("create", "passwordProblem", CreateProfilePage.PasswordProblem.Empty,
                    CreateProfilePage.PasswordProblem.Different, creating),
                row("picker", "problem", "This icon can't be saved.", "", creating),
                row("window", "changesLost", true, false, { frame: 4 }),
                row("window", "unlockAttempt", LockPage.Attempt.Refused, LockPage.Attempt.Idle,
                    { frame: 4 }),
                row("settings", "sourceProblem", "This can't be saved.", "", { screen: "settings" }),
                row("settings", "lockProblem", "This can't be saved.", "", { screen: "settings" }),
                row("settings", "popupProblem", "This can't be saved.", "", { screen: "settings" }),
                row("settings", "homeDomainsProblem", "This can't be saved.", "", { screen: "settings" })
            ]
        }
        function test_messagesKeepTheFocusInSight(data) {
            open(data.properties.creating ? profilesComponent : browserComponent, sizes()[0],
                 data.properties)
            if (data.properties.screen)
                surface.settle()
            if (data.tag.startsWith("picker"))
                click("Pick an icon")
            if (data.tag.startsWith("settings"))
                click("Source, locking and pop-ups")
            const page = data.page()
            const column = Finder.all(data.properties.frame ? theOne(LockPage) : page,
                                      item => item instanceof LeafColumn)[0]
            const area = Finder.all(column, item => item instanceof ScrollArea)[0]
            const controls = Finder.all(area, item => item.activeFocusOnTab && item.enabled)
            verify(controls.length > 0)
            const messages = () => Finder.all(area, item => item instanceof ProblemText).length
            for (const control of controls) {
                control.forceActiveFocus(Qt.TabFocusReason)
                waitForPolish(root.Window.window)
                verify(shown(control), description(control))
                const before = messages()
                page[data.name] = data.on
                waitForPolish(root.Window.window)
                verify(messages() > before || data.name === "passwordProblem")
                const now = root.Window.activeFocusItem
                verify(shown(now), "with the message: " + description(now))
                page[data.name] = data.off
                waitForPolish(root.Window.window)
                verify(shown(now), "without it: " + description(now))
            }
        }
        function test_enterAfterScrollingAway() {
            open(profilesComponent, sizes()[0], { creating: true })
            const form = theOne(CreateProfilePage)
            const area = Finder.all(form, item => item instanceof ScrollArea)[0]
            const passwords = all(item => item instanceof PasswordInput)
            const problem = () => Finder.all(form, item => item instanceof ProblemText)[0]
            const scrollAway = () => {
                mouseWheel(area, area.width / 2, area.height / 2, 0, 120 * 30)
                tryCompare(area, "scrolledByHand", false)
                compare(area.offset, 0)
            }
            reach(passwords[1])
            verify(area.offset > 0)
            scrollAway()
            // What changes by itself leaves it there.
            form.pictureProblem = CreateProfilePage.PictureProblem.TooLarge
            waitForPolish(root.Window.window)
            compare(area.offset, 0)
            form.pictureProblem = CreateProfilePage.PictureProblem.None

            const box = theOne(T.CheckBox)
            keyClick(Qt.Key_Return)
            waitForPolish(root.Window.window)
            verify(box.activeFocus)
            verify(shown(box) && shown(problem()), description(box))
            compare(problem().text, "Please read this first")
            keyClick(Qt.Key_Space)
            reach(all(item => item instanceof TextBox)[0])
            type("school")
            reach(passwords[0])
            type("abc")
            reach(passwords[1])
            type("different")
            scrollAway()
            keyClick(Qt.Key_Return)
            waitForPolish(root.Window.window)
            verify(passwords[1].activeFocus)
            verify(shown(passwords[1]), description(passwords[1]))
            compare(problem().text, "The passwords are not the same.")
        }

        function test_pageActions_data() {
            return [{ tag: "wide", width: 1440, height: 900 },
                    { tag: "narrow", width: 720, height: 900 }]
        }
        function test_pageActions(data) {
            open(profilesComponent, data, { creating: true })
            type("school")
            const form = all(item => item instanceof CreateProfilePage)[0]
            checkActions(form, ["Create profile", "Cancel"])
            click("Pick an icon")
            const picker = all(item => item instanceof IconPicker)[0]
            const tiles = Finder.all(picker, item => item instanceof T.Button && item.iconId !== undefined)
            tryVerify(() => tiles.some(tile => tile.activeFocus))
            waitForPolish(root.Window.window)
            compare(tiles.length, 50)
            for (const tile of tiles) {
                compare(tile.width, tile.height, tile.label)
                compare(Finder.placeIn(tile.background, tile), Qt.rect(0, 0, tile.width, tile.height))
                const picture = Finder.all(tile, item => item instanceof RoundedPicture)[0]
                const box = Finder.placeIn(picture, tile)
                compare([box.width, box.height], [64, 64], tile.label)
                const gap = box.left
                verify(gap > tile.background.border.width, tile.label)
                compare([box.top, tile.width - box.right, tile.height - box.bottom],
                        [gap, gap, gap], tile.label)
                if (data.width === 1440)
                    verify(shown(tile), description(tile))
            }
            const chosen = tiles.find(tile => tile.Accessible.selected)
            mouseMove(chosen)
            tryCompare(chosen, "hovered", true)
            compare(chosen.background.width, chosen.background.height)
            mouseMove(root, 1, 1)
            keyClick(Qt.Key_Right)
            const focused = tiles.find(tile => tile.activeFocus)
            const ring = Finder.all(focused, item => item instanceof FocusRing)[0]
            compare(ring.width, ring.height)
            compare(Finder.centerX(ring, focused), focused.width / 2)
            compare(Finder.centerY(ring, focused), focused.height / 2)
            checkActions(picker, ["Cancel"])
        }

        function checkActions(page, names) {
            const area = Finder.all(page, item => item instanceof ScrollArea)[0]
            for (const name of names) {
                const button = Finder.all(page, item => item instanceof LeafButton && item.text === name)[0]
                verify(shown(button), description(button))
                const position = Finder.placeIn(button, root)
                verify(position.top >= Finder.placeIn(area, root).bottom, name)
                area.scrollTo(area.contentLength)
                waitForPolish(root.Window.window)
                compare(Finder.placeIn(button, root), position)
                area.scrollTo(0)
            }
        }

        function test_createInitialOpen() {
            // Match the visual fixture's initial creating=true, not a later page switch.
            root.width = 900
            root.height = 600
            root.Window.window.width = 900
            root.Window.window.height = 600
            tryCompare(root.Window.window, "width", 900)
            tryCompare(root.Window.window, "height", 600)
            surface = createTemporaryObject(setupComponent, root, { creating: true })
            verify(surface)
            surface.settle()
            root.forceActiveFocus(Qt.OtherFocusReason)
            waitForPolish(root.Window.window)
            const headings = all(item => item instanceof LeafHeading
                                         && item.text === "Create a profile")
            compare(headings.length, 1)
            const leaf = all(item => item instanceof LeafColumn)[0]
            const area = Finder.all(leaf, item => item instanceof ScrollArea)[0]
            compare(area.offset, 0)
            // The shared top row belongs to the window, outside SetupView.
            compare(Finder.placeIn(leaf, root).y, Theme.paneLabel)
            compare(Finder.placeIn(headings[0], root).y, Theme.paneLabel + Theme.leafMargin)
            verify(shown(headings[0]), "Initial create heading is inside its clipping ancestors")
        }
        function test_create_data() { return sizes() }
        function test_create(data) {
            open(profilesComponent, data)
            walk()
            click("Create a profile")
            walk()
            reach(all(item => item instanceof T.CheckBox)[0])
            keyClick(Qt.Key_Space)
            click("Create profile")
            verify(all(item => item instanceof UiText && item.text === "Type a handle.").length)
            const handle = all(item => item instanceof TextBox)[0]
            reach(handle)
            type("school")
            const passwords = all(item => item instanceof PasswordInput)
            reach(passwords[0])
            type("abc")
            reach(passwords[1])
            type("different")
            keyClick(Qt.Key_Return)
            verify(all(item => item instanceof UiText
                               && item.text === "The passwords are not the same.").length)
            walk()
            click("Cancel")
            click("Create a profile")
            compare(all(item => item instanceof TextBox)[0].text, "")
            reach(all(item => item instanceof TextBox)[0])
            type("school")
            reach(all(item => item instanceof T.CheckBox)[0])
            keyClick(Qt.Key_Space)
            const clean = all(item => item instanceof PasswordInput)
            reach(clean[0]); type("meow")
            reach(clean[1]); type("meow")
            surface.fake.refusesToCreate = true
            click("Create profile")
            tryVerify(() => all(item => item instanceof ProblemText
                                       && item.text.startsWith("The profile was not created.")).length > 0)
            walk()
            surface.fake.refusesToCreate = false
            reach(clean[0]); type("meow")
            reach(clean[1]); type("meow")
            click("Create profile")
            tryVerify(() => all(item => item instanceof Book).length > 0)
            compare(surface.fake.receivedPasswords(), ["meow", "meow"])
            compare(surface.selectedProfile, "school")
            walk()
        }
        function test_profiles_data() { return sizes() }
        function test_profiles(data) {
            open(profilesComponent, data)
            for (let index = 0; index < 12; ++index)
                surface.fake.add("profile" + index, "meow")
            waitForPolish(root.Window.window)
            walk()
            click("profile11")
            compare(surface.selectedProfile, "profile11")
            const password = all(item => item instanceof PasswordInput)[0]
            reach(password); type("meow"); keyClick(Qt.Key_Return)
            tryVerify(() => all(item => item instanceof Book).length > 0)
            surface.fake.failsToLock = true
            click("Close profile11")
            tryVerify(() => all(item => item instanceof FlatButton
                                       && item.text === "Lock it again").length > 0)
            walk()
            click("Lock it again")
            surface.fake.failsToLock = false
            click("Lock it again")
            tryVerify(() => all(item => item instanceof PasswordInput).length > 0)
        }
        function test_lostChanges_data() { return sizes() }
        function test_lostChanges(data) {
            open(browserComponent, data, { frame: 4 })
            surface.changesLost = true
            surface.lockReason = "Locked because Wakaba could not read or save this profile"
            walk()
            verify(all(item => item.objectName === "profileChangesLost"
                               && item.text === "The last changes could not be saved").length > 0)
            const password = all(item => item instanceof PasswordInput)[0]
            reach(password)
            type("meow")
            keyClick(Qt.Key_Return)
            tryCompare(surface, "personalLocked", false)
        }
        function test_places_data() {
            const rows = []
            for (const data of sizes())
                for (const screen of ["settings", "global", "global-example", "records", "forget", "forget-all"])
                    rows.push({ tag: data.tag + "-" + screen, width: data.width,
                                height: data.height, screen: screen })
            return rows
        }
        function test_places(data) {
            open(browserComponent, data, { screen: data.screen })
            surface.settle()
            // Collect the keyboard stops after ListView has laid out the new delegates.
            waitForPolish(root.Window.window)
            walk()
            if (data.screen === "settings") {
                click("Source, locking and pop-ups")
                click("Lock after no use")
                const choices = all(item => item instanceof ChoiceList)[0]
                const selected = Finder.all(choices, item => item.Accessible.checked)[0]
                reach(selected)
                for (let step = 0; step < choices.choices.length
                         && root.Window.activeFocusItem.Accessible.name !== "Never"; ++step) {
                    keyClick(Qt.Key_Down)
                    visibleControl(root.Window.activeFocusItem)
                }
                compare(root.Window.activeFocusItem.Accessible.name, "Never")
                compare(surface.settingsPage.lockMinutes, 0)
                const popup = "Show a notice when a site tries to open another page."
                click(popup)
                compare(surface.settingsPage.showPopupNotice, false)
                const computer = "Lock when the computer sleeps, the screen locks or someone switches users."
                click(computer)
                compare(surface.settingsPage.lockWithComputer, false)
                surface.settingsPage.lockProblem = "Could not save this setting."
                walk()
            } else if (data.screen === "global-example") {
                click("Let sites ask to use the microphone.")
                compare(surface.settingsPage.microphone, false)
                const camera = all(item => item instanceof SettingSwitch
                                   && item.words === "Let sites ask to use the camera.")[0]
                verify(camera.locked)
                verify(!camera.on)
            } else if (data.screen === "forget" || data.screen === "forget-all") {
                const page = surface.recordsPage
                const allSites = data.screen === "forget-all"
                const safe = allSites ? "Keep sites" : "Keep site"
                const confirm = allSites ? "Forget all sites" : "Forget wikipedia.org"
                answers(safe, confirm)
                click(safe)
                compare(page.question, SiteRecordsPage.Question.None)
                verify(page.fakeRecords.rowCount() > 0)
                if (allSites) page.askAll()
                else page.ask("wikipedia.org")
                answers(safe, confirm)
                click(confirm)
                compare(page.progress, ForgetQuestion.Progress.Working)
                tryCompare(page, "progress", ForgetQuestion.Progress.Idle)
                if (allSites)
                    compare(page.fakeRecords.rowCount(), 0)
                else
                    tryVerify(() => !all(item => item instanceof SiteRow
                                            && item.site === "wikipedia.org").length)
            }
        }
        function test_manyRecords_data() { return sizes() }
        function test_manyRecords(data) {
            open(browserComponent, data, { screen: "records" })
            surface.settle()
            surface.recordsPage.fakeRecords.addMany(200, 40)
            waitForPolish(root.Window.window)
            const list = all(item => item instanceof SiteList)[0]
            list.focusSite()
            visibleControl(root.Window.activeFocusItem)
            keyClick(Qt.Key_End)
            waitForPolish(root.Window.window)
            visibleControl(root.Window.activeFocusItem)
            const viewport = Finder.all(list, item => item instanceof ListView)[0]
            const before = viewport.contentY
            mouseWheel(viewport, viewport.width / 2, viewport.height / 2, 0, 1200)
            tryVerify(() => viewport.contentY < before)
            keyClick(Qt.Key_End)
            visibleControl(root.Window.activeFocusItem)
            // The row is in sight when the wheel begins to turn, and stays there.
            const end = viewport.contentY
            mouseWheel(viewport, viewport.width / 2, viewport.height / 2, 0, 1200)
            keyClick(Qt.Key_End)
            wait(200)
            compare(viewport.contentY, end)
            keyClick(Qt.Key_Delete)
            tryCompare(surface.recordsPage, "question", SiteRecordsPage.Question.ForgetSite)
            reach(named("Keep site"))
            keyClick(Qt.Key_Return)
            compare(surface.recordsPage.question, SiteRecordsPage.Question.None)
        }
        function test_questions_data() {
            const rows = []
            for (const data of sizes())
                for (let kind = QuestionCard.Kind.Message; kind <= QuestionCard.Kind.EndSaving; ++kind)
                    rows.push({ tag: data.tag + "-" + kind, width: data.width,
                                height: data.height, kind: kind })
            return rows
        }
        function test_questions(data) {
            open(browserComponent, data, { frame: 17 })
            const page = all(item => item instanceof FakePage)[0]
            const question = createTemporaryObject(questionComponent, page)
            verify(question)
            question.show(data.kind, "a".repeat(200) + ".example",
                          "Long message\n".repeat(200), "answer", true)
            const accepted = spy(question, "accepted")
            const dismissed = spy(question, "dismissed")
            const silenced = spy(question, "silenced")
            question.takeFocus()
            tryVerify(() => question.ready)
            const buttons = Finder.all(question, item => item instanceof FlatButton)
            for (const item of buttons) {
                reach(item)
                if (item.text !== "Stop these messages")
                    for (const other of buttons.filter(b => b.text !== "Stop these messages"))
                        visibleControl(other)
            }
            for (const item of buttons)
                for (const other of buttons)
                    if (item !== other) disjoint(item, other)
            reach(buttons[0])
            keyClick(Qt.Key_Escape)
            compare(data.kind === QuestionCard.Kind.Message ? accepted.count : dismissed.count, 1)
            const yes = buttons.find(item => !["Stay here", "Cancel", "Stop these messages"].includes(item.text))
            reach(yes)
            mouseClick(yes)
            compare(accepted.count, data.kind === QuestionCard.Kind.Message ? 2 : 1)
            const stop = buttons.find(item => item.text === "Stop these messages")
            reach(stop); mouseClick(stop)
            compare(silenced.count, 1)
        }
        // What is pressed stays under the mouse, or it lets go of something else.
        function test_nothingMovesWhilePressed() {
            open(browserComponent, sizes()[0], { frame: 17 })
            const strip = all(item => item instanceof DownloadStrip)[0]
            verify(createTemporaryObject(downloadComponent, strip.parent))
            waitForPolish(root.Window.window)
            const page = all(item => item instanceof FakePage)[0]
            const pressed = createTemporaryObject(pressedComponent, page)
            surface.focusAddress(Qt.OtherFocusReason)
            const top = () => page.mapToItem(root, 0, 0).y
            const before = top()
            verify(before + page.height > root.height)
            mousePress(pressed, 60, 10)
            verify(pressed.activeFocus)
            waitForPolish(root.Window.window)
            wait(100)
            compare(top(), before)
            mouseRelease(pressed, 60, 10)
            compare(top(), before)
            // The keyboard brings all of it into view.
            surface.focusAddress(Qt.OtherFocusReason)
            pressed.forceActiveFocus(Qt.TabFocusReason)
            tryVerify(() => top() + page.height <= root.height + 0.51)
        }

        function test_download_data() { return sizes() }
        function test_download(data) {
            open(browserComponent, data, { frame: 17 })
            const strip = all(item => item instanceof DownloadStrip)[0]
            walk()
            const name = all(item => item.Accessible.name === "File name")[0]
            reach(name)
            const folder = all(item => item instanceof FolderChoice)[0]
            reach(folder)
            keyClick(Qt.Key_Space)
            keyClick(Qt.Key_End)
            keyClick(Qt.Key_Return)
            tryCompare(strip, "folder", 3)
            const prefix = Finder.all(strip, item => item instanceof ScrollArea)[0]
            if (prefix.contentLength > prefix.width && prefix.offset > 0) {
                const before = prefix.offset
                mouseWheel(prefix, prefix.width / 2, prefix.height / 2, 0, 1200)
                tryVerify(() => prefix.offset < before)
                reach(name)
                reach(folder)
            }
            visibleControl(named("Save"))
            visibleControl(named("Cancel"))
            disjoint(named("Save"), named("Cancel"))
            click("Save")
            tryCompare(strip, "phase", DownloadStrip.Phase.Saving)
            compare(strip.path, "~/Pictures/volcano.pdf")
            walk()
            tryCompare(strip, "phase", DownloadStrip.Phase.Saved)
            click("Dismiss")
            verify(!strip.visible)
        }
        function test_downloadCancelStopAndFailure_data() { return sizes() }
        function test_downloadCancelStopAndFailure(data) {
            open(browserComponent, data, { frame: 17 })
            const strip = all(item => item instanceof DownloadStrip)[0]
            strip.canStop = true
            const stopped = spy(strip, "stopRequested")
            walk()
            click("Stop asking for this page")
            compare(stopped.count, 1)
            click("Cancel")
            verify(!strip.visible)
            strip.visible = true
            strip.phase = DownloadStrip.Phase.Failed
            strip.problem = "The file could not be saved. ".repeat(12)
            walk()
            click("Dismiss")
            verify(!strip.visible)
        }
        function test_stackedStrips_data() { return sizes() }
        function test_stackedStrips(data) {
            open(browserComponent, data, { frame: 17 })
            const original = all(item => item instanceof DownloadStrip)[0]
            const extra = createTemporaryObject(downloadComponent, original.parent)
            const last = createTemporaryObject(downloadComponent, original.parent, { canStop: true })
            verify(extra && last)
            waitForPolish(root.Window.window)
            const saved = spy(last, "saveRequested")
            for (const strip of [original, extra, last]) {
                const buttons = Finder.all(strip, item => item instanceof FlatButton
                                           && ["Save", "Cancel"].includes(item.text))
                reach(buttons[0])
                visibleControl(buttons[1])
                disjoint(buttons[0], buttons[1])
            }
            const lastSave = Finder.all(last, item => item instanceof FlatButton && item.text === "Save")[0]
            reach(lastSave); mouseClick(lastSave)
            compare(saved.count, 1)
            compare(saved.signalArguments[0][0], "another.pdf")
            const book = all(item => item instanceof Book)[0]
            disjoint(last, book)
            verifySiblings()
            const page = all(item => item instanceof FakePage)[0]
            const question = createTemporaryObject(questionComponent, page)
            verify(question)
            question.show(QuestionCard.Kind.Close, "example", "", "", false)
            const dismissed = spy(question, "dismissed")
            const accepted = spy(question, "accepted")
            question.takeFocus()
            tryVerify(() => question.ready)
            answers("Stay here", "Close")
            keyClick(Qt.Key_Return)
            compare(dismissed.count, 1)
            answers("Stay here", "Close")
            click("Close")
            compare(accepted.count, 1)
        }
    }
}
