// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import QtTest
import Wakaba.Fakes
import Wakaba.Ui
import Wakaba.Window

import "Finder.js" as Finder
import "qrc:/qt/qml/Wakaba/Window/LockReasons.js" as LockReasons

// The screens and the real profiles together. Only the encryption is fake.
Item {
    id: root

    width: 1440
    height: 900

    Component {
        id: windowComponent

        FakeShell {
            width: root.width
            height: root.height
        }
    }
    Component {
        id: spyComponent

        SignalSpy {}
    }

    TestCase {
        name: "Shell"
        when: windowShown

        property FakeShell window

        function open(handles) {
            window = createTemporaryObject(windowComponent, root)
            verify(window)
            for (const handle of handles)
                window.fake.add(handle, "meow")
            waitForPolish(root.Window.window)
        }
        function all(matches) {
            return Finder.all(window, matches)
        }
        function button(name) {
            const found = all((item) => item instanceof T.AbstractButton && item.Accessible.name === name)
            compare(found.length, 1, name)
            return found[0]
        }
        function click(name) {
            waitForPolish(root.Window.window)
            const target = button(name)
            target.forceActiveFocus(Qt.TabFocusReason)
            waitForPolish(root.Window.window)
            mouseClick(target)
        }
        function shows(type) {
            return all((item) => item instanceof type).length > 0
        }
        function texts() {
            return all((item) => item instanceof UiText)
                    .map((item) => item instanceof LeafText ? item.Accessible.name : item.text)
        }
        function type(text) {
            for (const letter of text)
                keyClick(letter)
        }
        function unlock(password) {
            verify(all((item) => item instanceof PasswordInput)[0].activeFocus)
            type(password)
            keyClick(Qt.Key_Return)
        }
        // What the column says about each profile.
        function states() {
            return all((item) => item instanceof ProfileButton && item.passwordProfile)
                    .map((item) => item.handle + ": " + item.Accessible.description)
        }
        // Whether nothing of a profile can be seen.
        function nothingOpen() {
            return !shows(Book) && !shows(TabStrip) && !shows(AddressRow)
                    && !texts().some((text) => text.includes("olcano"))
        }
        function fillForm(handle, first, second) {
            const box = all((item) => item instanceof TextBox)[0]
            verify(box.activeFocus)
            type(handle)
            mouseClick(all(item => item instanceof T.CheckBox)[0])
            const fields = all((item) => item instanceof PasswordInput)
            fields[0].forceActiveFocus()
            type(first)
            fields[1].forceActiveFocus()
            type(second)
            keyClick(Qt.Key_Return)
        }

        // The numbers of the core are those of the screens.
        function test_sameNumbers() {
            const core = ProfilesController
            compare([core.UnlockIdle, core.UnlockChecking, core.UnlockRefused],
                    [LockPage.Attempt.Idle, LockPage.Attempt.Checking, LockPage.Attempt.Refused])
            compare([core.CreateIdle, core.CreateWorking, core.CreateFailed],
                    [CreateProfilePage.Attempt.Idle, CreateProfilePage.Attempt.Working,
                     CreateProfilePage.Attempt.Failed])
            open(["school"])
            const problem = CreateProfilePage.HandleProblem
            const controller = window.controller
            compare(controller.handleProblem("home"), problem.None)
            compare(controller.handleProblem("  "), problem.Empty)
            compare(controller.handleProblem("a".repeat(33)), problem.TooLong)
            compare(controller.handleProblem("a\nb"), problem.Unusable)
            compare(controller.handleProblem("SCHOOL"), problem.Taken)
        }

        function test_reasons() {
            compare(LockReasons.reasonText(7, 0),
                    "Locked because Wakaba could not read or save this profile")
            compare(LockReasons.reasonText(1, 0), "You locked it")
            compare(LockReasons.reasonText(2, 15), "Locked after 15 minutes without use")
            compare(LockReasons.reasonText(2, 1), "Locked after 1 minute without use")
            compare(LockReasons.reasonText(2, 60), "Locked after 1 hour without use")
            compare(LockReasons.reasonText(2, 0), "Locked after a while without use")
            const others = [0, 3, 4, 5, 6].map((reason) => LockReasons.reasonText(reason, 0))
            compare(new Set(others).size, 5)
        }

        function checkSetupMenu() {
            verify(shows(ProfileColumn) && shows(TopRow) && nothingOpen())
            verify(!shows(TabItem))
            verify(texts().includes("No profile: nothing saved"))
            const entries = () => Finder.all(window.T.Overlay.overlay, item => item instanceof MenuEntry)
                                        .map(item => item.text)
            const before = root.Window.activeFocusItem
            keyClick(Qt.Key_F10)
            tryVerify(() => entries().includes("About Wakaba"))
            verify(!entries().includes("New tab") && !entries().includes("Show the source"))
            keyClick(Qt.Key_Escape)
            tryCompare(root.Window, "activeFocusItem", before)
        }

        function test_firstStart() {
            open([])
            verify(shows(FirstStartPage))
            verify(!texts().includes("No profiles yet"))
            checkSetupMenu()
            keyClick(Qt.Key_Return)
            verify(shows(CreateProfilePage))
            verify(texts().includes("Create a profile") && !texts().includes("No profiles yet"))
            checkSetupMenu()
            window.fake.delay = 500
            fillForm("school", "abc d", "abc d")
            verify(button("Creating..."))
            tryVerify(() => shows(Book))
            compare(states(), ["school: Unlocked"])
            compare(window.fake.receivedPasswords(), ["abc d"])
            verify(button("school: encrypted on disk"))

            // What was chosen is what unlocks it.
            click("Close school")
            tryVerify(() => shows(LockPage) && states()[0] === "school: Locked")
            verify(nothingOpen())
            verify(texts().includes("You locked it"))
            unlock("abc")
            tryVerify(() => texts().includes("Wrong password. You can try as often as you like."))
            verify(nothingOpen())
            unlock("abc d")
            tryVerify(() => shows(Book))
        }

        function test_anotherProfile() {
            open(["school"])
            unlock("meow")
            tryVerify(() => shows(Book))
            click("Add profile")
            verify(shows(CreateProfilePage))
            checkSetupMenu()
            verify(!texts().includes("No profiles yet"))
            fillForm("School", "abc", "abc")
            verify(texts().includes("Another profile has this handle."))
            click("Cancel")
            verify(shows(Book))
            // Nothing was kept from the form.
            click("Add profile")
            compare(all((item) => item instanceof TextBox)[0].text, "")

            fillForm("home", "abc", "abc")
            tryVerify(() => shows(Book))
            compare(states(), ["school: Unlocked", "home: Unlocked"])
            compare(window.selectedProfile, "home")
            compare(window.fake.receivedPasswords(), ["meow", "abc"])
        }

        function test_creationThatFails() {
            open([])
            window.fake.refusesToCreate = true
            keyClick(Qt.Key_Return)
            fillForm("school", "abc", "abc")
            const failure = (text) => text.startsWith("The profile was not created.")
            tryVerify(() => texts().some(failure))
            verify(!window.controller.hasProfiles)
            window.fake.refusesToCreate = false
            const fields = all((item) => item instanceof PasswordInput)
            verify(fields[0].activeFocus)
            type("abc")
            fields[1].forceActiveFocus()
            type("abc")
            keyClick(Qt.Key_Return)
            tryVerify(() => shows(Book))
        }

        // In the middle, as the window shows it.
        function isRed(item) {
            return Qt.colorEqual(grabImage(root).pixel(Finder.centerX(item, root),
                                                       Finder.centerY(item, root)), "red")
        }
        function checkPictureNames(labels) {
            const visibleNames = item => item instanceof Text && labels.includes(item.text)
            compare(all(visibleNames).length, 0)
            compare(Finder.all(window.T.Overlay.overlay, visibleNames).length, 0)
        }

        function test_icon() {
            open([])
            keyClick(Qt.Key_Return)
            const controller = window.controller
            compare(controller.newIconId, "open-book")
            type("school")
            click("Pick an icon")
            tryVerify(() => button("Open Book").activeFocus)
            const picker = all(item => item instanceof IconPicker)[0]
            compare(picker.title, "Create a profile")
            const tiles = Finder.all(picker, item => item instanceof T.Button && item.iconId !== undefined)
            compare(tiles.length, 50)
            const labels = tiles.map(tile => tile.label)
            for (const tile of tiles) {
                compare(Finder.all(tile, item => item instanceof UiText).length, 0)
                verify(!Array.from(tile.data).some(item => item instanceof T.ToolTip), tile.label)
                compare(tile.Accessible.name, tile.label)
                verify(tile.label.length > 0)
                const picture = Finder.all(tile, item => item instanceof RoundedPicture)[0]
                compare([picture.width, picture.height], [64, 64])
            }
            const home = tiles[0]
            mouseMove(home)
            tryCompare(home, "hovered", true)
            verify(Qt.colorEqual(home.background.color, Theme.current))
            verify(Qt.colorEqual(home.background.border.color, Theme.quietButtonBorder))
            checkPictureNames(labels)
            mouseMove(root, 1, 1)
            keyClick(Qt.Key_Right)
            verify(tiles[labels.indexOf("Open Book") + 1].activeFocus)
            keyClick(Qt.Key_Home)
            for (const tile of tiles) {
                verify(tile.activeFocus && tile.visualFocus, tile.Accessible.name)
                compare(tiles.filter(item => item.activeFocusOnTab).length, 1)
                compare(Finder.all(tile, item => item instanceof FocusRing).length, 1)
                checkPictureNames(labels)
                keyClick(Qt.Key_Right)
            }
            verify(tiles[49].activeFocus)
            keyClick(Qt.Key_Left)
            verify(tiles[48].activeFocus)
            keyClick(Qt.Key_Tab)
            verify(button("Or use your own picture").activeFocus)
            keyClick(Qt.Key_Backtab, Qt.ShiftModifier)
            verify(tiles[48].activeFocus)
            keyClick(Qt.Key_Escape)
            verify(button("Pick an icon").activeFocus)
            compare(controller.newIconId, "open-book")
            for (const key of [Qt.Key_Return, Qt.Key_Space]) {
                click("Pick an icon")
                tryVerify(() => shows(IconPicker) && root.Window.window.activeFocusItem.iconId !== undefined)
                keyClick(key === Qt.Key_Return ? Qt.Key_End : Qt.Key_Home)
                const chosen = root.Window.window.activeFocusItem.iconId
                keyClick(key)
                verify(!shows(IconPicker))
                compare(controller.newIconId, chosen)
            }
            click("Pick an icon")
            click("Bunny")
            compare(controller.newIconId, "bunny")
            checkPictureNames(labels)
            compare(all(item => item instanceof TextBox)[0].text, "school")
            mouseClick(all(item => item instanceof T.CheckBox)[0])
            const fields = all(item => item instanceof PasswordInput)
            for (const field of fields) {
                field.forceActiveFocus()
                type("abc")
            }
            keyClick(Qt.Key_Return)
            tryVerify(() => shows(Book))
            compare(controller.iconId, "bunny")
            compare(window.deep, ProfileIcons.deep("bunny"))
            compare(button("school").picture, ProfileIcons.picture("bunny", 42))
            click("Settings")
            checkPictureNames(labels)
            click("Pick an icon")
            const settingsPicker = all(item => item instanceof IconPicker)[0]
            compare(settingsPicker.title, "Settings")
            const targets = Finder.all(settingsPicker, item => item instanceof FlatButton
                                       && ["school", "Guest", "No profile"].includes(item.text))
            compare(targets.length, 3)
            for (const [i, id] of ["bunny", "guest", "no-profile"].entries()) {
                const image = Finder.all(targets[i], item => item instanceof RoundedPicture)[0]
                compare(image.source, ProfileIcons.picture(id, 30))
            }
            compare(Finder.all(settingsPicker, item => item.glyph === "close").length, 0)
            click("Home")
            compare(controller.iconId, "home")
            checkPictureNames(labels)
            compare(window.base, ProfileIcons.base("home"))
            const stored = []
            window.pickModeIcon = (kind, id) => {
                stored.push([kind, id])
                return ""
            }
            for (const name of ["Guest", "No profile"]) {
                click("Pick an icon")
                waitForPolish(root.Window.window)
                const panel = all(item => item instanceof IconPicker)[0]
                const target = Finder.all(panel, item => item instanceof FlatButton && item.text === name)[0]
                mouseClick(target)
                compare(panel.targetName, name)
                verify(!Finder.all(panel, item => item.text === "Or use your own picture").length)
                click("Bunny")
                compare(stored.pop(),
                        [name === "Guest" ? Theme.WindowKind.Guest : Theme.WindowKind.NoProfile, "bunny"])
                compare(controller.iconId, "home")
            }
            click("Pick an icon")
            window.replacePicture(window.fake.pictureFile(false))
            verify(shows(IconPicker))
            compare(controller.iconId, "home")
            window.replacePicture(window.fake.pictureFile())
            verify(!shows(IconPicker))
            compare(controller.iconId, "")
            compare(button("school").picture, controller.picture)
        }

        function test_usualPicture() {
            open(["school"])
            unlock("meow")
            tryVerify(() => shows(Book))
            click("Settings")
            const picks = []
            window.pickModeIcon = (kind, id) => {
                picks.push([kind, id])
                return ""
            }
            for (const [name, kind] of [["Guest", Theme.WindowKind.Guest],
                                        ["No profile", Theme.WindowKind.NoProfile]]) {
                click("Pick an icon")
                waitForPolish(root.Window.window)
                const panel = all(item => item instanceof IconPicker)[0]
                const tiles = () => Finder.all(panel, it => it instanceof T.Button && it.iconId !== undefined)
                compare(tiles().length, 50)
                const target = Finder.all(panel, it => it instanceof FlatButton && it.text === name)[0]
                mouseClick(target)
                waitForPolish(root.Window.window)
                compare(panel.kind, kind)
                const choices = tiles()
                compare(choices.length, 51)
                const first = choices[0]
                compare(first.Accessible.name, "The usual picture")
                compare(Finder.all(first, it => it instanceof UiText).length, 0)
                compare(Finder.all(first, it => it instanceof RoundedPicture)[0].source,
                        ProfileIcons.picture(Theme.defaultIcon(kind), 64))
                verify(first.Accessible.selected)
                const property = kind === Theme.WindowKind.Guest ? "guestIcon" : "noProfileIcon"
                window[property] = ""
                verify(first.Accessible.selected)
                window[property] = "bunny"
                verify(!first.Accessible.selected)
                compare(choices.filter(it => it.Accessible.selected).map(it => it.iconId), ["bunny"])
                if (kind === Theme.WindowKind.Guest) {
                    mouseClick(first)
                } else {
                    panel.focusChoice()
                    keyClick(Qt.Key_End)
                    verify(choices[50].activeFocus)
                    keyClick(Qt.Key_Home)
                    verify(first.activeFocus)
                    keyClick(Qt.Key_Right)
                    verify(choices[1].activeFocus)
                    keyClick(Qt.Key_Left)
                    keyClick(Qt.Key_Return)
                }
                compare(picks.pop(), [kind, ""])
                verify(!shows(IconPicker))
            }
        }

        function test_color() {
            open([])
            keyClick(Qt.Key_Return)
            const controller = window.controller
            type("school")
            click("Pick a color")
            click("Rose")
            compare(controller.newColorId, "rose")
            mouseClick(all(item => item instanceof T.CheckBox)[0])
            for (const field of all(item => item instanceof PasswordInput)) {
                field.forceActiveFocus()
                type("abc")
            }
            keyClick(Qt.Key_Return)
            tryVerify(() => shows(Book))
            compare(controller.colorId, "rose")
            const rose = ProfileIcons.chrome("", "", "rose").deep
            compare(window.deep, rose)
            click("Settings")
            const settings = button("Pick a color")
            settings.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            tryVerify(() => shows(ColorPicker))
            verify(!shows(IconPicker))
            keyClick(Qt.Key_Escape)
            verify(!shows(ColorPicker))
            verify(button("Pick a color").activeFocus)
            compare(controller.colorId, "rose")
            click("Pick a color")
            click("Like the picture")
            verify(!shows(ColorPicker))
            compare(controller.colorId, "")
            verify(!Qt.colorEqual(window.deep, rose))
            // What is picked for another place changes nothing of this one. When it can't be saved
            // the page stays and says so.
            const stored = []
            let problem = "Not saved."
            window.pickModeColor = (kind, id) => {
                stored.push([kind, id])
                return problem
            }
            click("Pick a color")
            waitForPolish(root.Window.window)
            const panel = all(item => item instanceof ColorPicker)[0]
            mouseClick(Finder.all(panel, item => item instanceof FlatButton && item.text === "Guest")[0])
            click("Mint")
            compare(stored, [[Theme.WindowKind.Guest, "mint"]])
            verify(shows(ColorPicker))
            compare(panel.problem, problem)
            problem = ""
            click("Mint")
            verify(!shows(ColorPicker))
            compare(controller.colorId, "")
            // Something else of the bar was chosen.
            click("Pick a color")
            controller.lock()
            tryVerify(() => !shows(ColorPicker))
        }

        function test_picture() {
            open([])
            const spy = createTemporaryObject(spyComponent, root, { target: window,
                                                                   signalName: "pictureRequested" })
            keyClick(Qt.Key_Return)
            click("Choose a picture")
            compare(spy.count, 1)
            const controller = window.controller
            const before = controller.newPicture
            controller.choosePicture(window.fake.pictureFile(false))
            verify(texts().includes("Wakaba can't open this picture. Choose another one."))
            compare(controller.newPicture, before)
            controller.choosePicture(window.fake.pictureFile())
            verify(!texts().includes("Wakaba can't open this picture. Choose another one."))
            // It is drawn, though it is in no file.
            const form = all(item => item instanceof CreateProfilePage)[0]
            const picture = Finder.all(form, item => item instanceof RoundedPicture)[0]
            compare(picture.source, controller.newPicture)
            tryVerify(() => isRed(picture))

            all((item) => item instanceof TextBox)[0].forceActiveFocus()
            fillForm("school", "abc", "abc")
            tryVerify(() => shows(Book))
            verify(String(controller.picture).startsWith("file:"))
            const listed = all(item => item instanceof ProfileButton && item.passwordProfile
                                       && item.handle === "school")[0].contentItem
            compare(listed.source, controller.picture)
            tryVerify(() => isRed(listed))
        }

        function test_choosing() {
            open(["school", "personal", "general"])
            // All are locked at the start, and the first one is shown.
            compare(states(), ["school: Locked", "personal: Locked", "general: Locked"])
            compare(window.selectedProfile, "school")
            verify(texts().includes("Every profile is locked when Wakaba starts"))
            unlock("wrong")
            tryVerify(() => texts().some((text) => text.startsWith("Wrong password.")))
            // Not said of another one, nor later of this one.
            click("personal")
            verify(!texts().some((text) => text.startsWith("Wrong password.")))
            unlock("meow")
            tryVerify(() => shows(Book))
            click("school")
            verify(nothingOpen())
            verify(!texts().some((text) => text.startsWith("Wrong password.")))
            unlock("meow")
            tryVerify(() => shows(Book))

            const lock = button("Lock all")
            const before = Finder.placeIn(lock, window)
            const place = Finder.placeIn(button("No profile"), window)
            click("Lock all")
            tryCompare(window.controller, "lockProgress", 0)
            tryVerify(() => states().every((state) => state.endsWith(": Locked")))
            tryCompare(lock, "enabled", false)
            waitForPolish(root.Window.window)
            compare(Finder.placeIn(button("Lock all"), window), before)
            compare(Finder.placeIn(button("No profile"), window), place)
            mouseClick(window, before.x + before.width / 2, before.y + before.height / 2)
            compare(window.kind, Theme.WindowKind.Profiles)
            verify(nothingOpen())
        }

        // An unlock that is on its way doesn't outrun a lock.
        function test_lockWhileUnlocking() {
            open(["school"])
            window.fake.delay = 500
            unlock("meow")
            verify(button("Checking..."))
            click("Lock all")
            tryVerify(() => states()[0] === "school: Locked")
            wait(window.fake.delay + 100)
            compare(states(), ["school: Locked"])
            verify(nothingOpen())
            unlock("meow")
            tryVerify(() => shows(Book))
        }

        function test_returnToFailedLock() {
            open(["school", "personal"])
            unlock("meow")
            tryVerify(() => shows(Book))
            window.fake.failsToLock = true
            click("Close school")
            tryCompare(button("school"), "tip", "school, not locked yet")
            click("personal")
            verify(shows(PasswordInput))
            click("school")
            verify(shows(LockPage) && !shows(PasswordInput))
            window.fake.failsToLock = false
            click("Lock it again")
            tryCompare(button("school"), "tip", "school, locked")
        }

        function test_lockThatFails() {
            open(["school"])
            unlock("meow")
            tryVerify(() => shows(Book))
            window.fake.failsToLock = true
            click("Close school")
            // Nothing can be seen at once, but nobody says that it is locked.
            verify(nothingOpen())
            compare(states(), ["school: Locking..."])
            const failure = "Wakaba could not lock this profile. Some of it may still be open."
            tryVerify(() => texts().includes(failure))
            compare(states(), ["school: Not locked yet"])
            verify(texts().includes("Locking is not finished."))
            verify(texts().includes("school: not locked yet"))
            verify(!texts().some((text) => /Locked$|: locked$|^Unlock/.test(text)))
            verify(!shows(PasswordInput))
            click("Lock it again")
            tryVerify(() => texts().includes(failure))
            window.fake.failsToLock = false
            click("Lock it again")
            tryVerify(() => shows(PasswordInput))
            compare(states(), ["school: Locked"])
            verify(texts().includes("You locked it"))
        }

        function test_lockReasons() {
            open(["school"])
            unlock("meow")
            tryVerify(() => shows(Book))
            window.controller.setLockMinutes(30)
            window.fake.lock("school", 2)
            tryVerify(() => texts().includes("Locked after 30 minutes without use"))
            unlock("meow")
            tryVerify(() => shows(Book))
            window.fake.lock("school", 3)
            tryVerify(() => texts().includes("Locked when the computer went to sleep"))
        }

        function test_settings() {
            open(["school", "personal"])
            unlock("meow")
            tryVerify(() => shows(Book))
            click("Settings")
            verify(shows(SettingsPage))
            const notice = "Show a notice when a site tries to open another page."
            click("Source, locking and pop-ups")
            verify(texts().includes("Pop-ups"))
            click("Show the source beside the page")
            verify(window.sourceClosed)
            click("Lock after no use")
            click("2 hours")
            click(notice)
            click("Lock when the computer sleeps, the screen locks or someone switches users.")
            const controller = window.controller
            compare([controller.lockMinutes, controller.popupNotice, controller.lockWithComputer],
                    [120, false, false])

            // Another profile has its own.
            click("personal")
            verify(!shows(SettingsPage))
            // While it is locked only the global ones can be seen.
            click("Menu")
            const settings = () => Finder.all(window.T.Overlay.overlay, item => item instanceof MenuEntry
                                              && item.text === "Settings")[0]
            tryVerify(settings)
            waitForPolish(root.Window.window)
            mouseClick(settings())
            tryVerify(() => shows(SettingsPage))
            verify(texts().includes("Settings for Guest and No profile"))
            verify(!texts().includes("Profile settings") && !texts().includes("Locking"))
            window.placeLeft()
            unlock("meow")
            tryVerify(() => shows(Book))
            compare([controller.lockMinutes, controller.popupNotice, controller.lockWithComputer],
                    [15, true, true])
            click("school")
            compare(controller.lockMinutes, 120)

            // What could not be stored is not shown as if it was.
            window.fake.failsToStore = true
            click("Settings")
            click("Source, locking and pop-ups")
            if (!all(item => item instanceof ChoiceList).length)
                click("Lock after no use")
            click("1 minute")
            compare(controller.lockMinutes, 120)
            verify(button("2 hours").Accessible.checked)

            // Locking leaves the settings.
            window.fake.lock("school", 2)
            tryVerify(() => texts().includes("Locked after 2 hours without use"))
            verify(shows(LockPage) && !shows(SettingsPage))
        }

        // Only the notice about pages a site tries to open can be turned off.
        function test_popupNotice() {
            open(["school"])
            unlock("meow")
            tryVerify(() => shows(Book))
            window.popupBlocked = true
            verify(shows(PopupNotice))
            window.controller.setPopupNotice(false)
            verify(!shows(PopupNotice))
            window.controller.setPopupNotice(true)
            verify(shows(PopupNotice))
        }

        // The bar leads away from the welcome page and the form, and the settings are those of
        // the place that is selected.
        function test_places() {
            open([])
            verify(shows(FirstStartPage))
            compare(all(item => item instanceof ProfileButton && item.selected).length, 0)
            window.alternatePlace = true
            click("Guest")
            window.alternatePlace = false
            verify(!shows(FirstStartPage) && shows(Book))
            verify(button("Guest").selected)
            verify(texts().includes("Guest: kept until you close this window"))
            verify(button("Close Guest"))
            click("Settings")
            verify(texts().includes("Settings for Guest and No profile"))
            click("Pick an icon")
            tryVerify(() => texts().includes("Pick an icon for Guest"))
            window.pickModeIcon = () => "It didn't work."
            click("Bunny")
            verify(shows(IconPicker) && texts().includes("It didn't work."))
            window.pickModeIcon = (kind, id) => {
                window.guestIcon = id
                return ""
            }
            click("Bunny")
            verify(!shows(IconPicker))
            compare(window.deep, ProfileIcons.deep("bunny"))
            compare(button("Guest").picture, ProfileIcons.picture("bunny", 42))

            click("Add profile")
            verify(shows(CreateProfilePage) && !shows(SettingsPage))
            type("half a name")
            click("No profile")
            verify(!shows(CreateProfilePage) && shows(Book))
            verify(button("No profile").selected)
            // It stays as long as the window.
            compare(all(item => item instanceof T.AbstractButton
                        && item.Accessible.name === "Close Guest").length, 0)
            click("Add profile")
            compare(all(item => item instanceof TextBox)[0].text, "")
        }

        // Tab reaches everything on the first start, and nothing behind it.
        function test_tabKey() {
            open([])
            const wanted = all((item) => item.activeFocusOnTab && item.enabled)
            wanted[0].forceActiveFocus(Qt.TabFocusReason)
            for (const item of wanted) {
                verify(item.activeFocus, item.Accessible.name)
                keyClick(Qt.Key_Tab)
            }
            verify(wanted[0].activeFocus)
        }
    }
}
