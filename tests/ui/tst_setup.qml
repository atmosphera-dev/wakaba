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
        id: setupComponent

        FakeSetup {
            width: root.width
            height: root.height
        }
    }
    Component {
        id: spyComponent

        SignalSpy {}
    }

    TestCase {
        name: "Setup"
        when: windowShown

        property FakeSetup setup

        function open(creating) {
            setup = createTemporaryObject(setupComponent, root, { creating: creating })
            verify(setup)
            waitForPolish(root.Window.window)
        }
        function all(matches) {
            return Finder.all(setup, matches)
        }
        function named(name) {
            const found = all((item) => item.activeFocusOnTab
                                        && (item.Accessible.name || item.Accessible.description) === name)
            compare(found.length, 1, name)
            return found[0]
        }
        function texts() {
            return all((item) => item instanceof UiText).map((item) => item.text)
        }
        function problems() {
            return all((item) => item instanceof ProblemText).map((item) => item.text)
        }
        function fields() {
            return all((item) => item instanceof PasswordInput)
        }
        function warning() {
            return all(item => item instanceof T.CheckBox)[0]
        }
        function type(text) {
            for (const letter of text)
                keyClick(letter)
        }
        function spyOn(name) {
            return createTemporaryObject(spyComponent, root, { target: setup, signalName: name })
        }

        function test_firstStart_data() {
            return [{ tag: "Use Guest", name: "guestChosen" },
                    { tag: "Use no profile", name: "noProfileChosen" }]
        }
        function test_firstStart(data) {
            open(false)
            const logo = all(item => item instanceof Brand)[0]
            compare(logo.status, Image.Ready)
            compare(logo.Accessible.name, "Wakaba")
            verify(texts().includes("Sites can store things here until you close this window. Then it's all gone. "
                                    + "Use Guest if you need to sign in."))
            verify(texts().includes("Sites can't store anything here, not even while the tab is open. "
                                    + "Use this if you're just reading."))
            verify(named("Create a profile").visualFocus)
            const spy = spyOn(data.name)
            mouseClick(named(data.tag))
            compare(spy.count, 1)
            named(data.tag).forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            compare(spy.count, 2)
        }

        function test_toTheFormAndBack() {
            open(false)
            const spy = spyOn("canceled")
            keyClick(Qt.Key_Return)
            verify(setup.creating)
            const handle = named("Handle")
            verify(handle.activeFocus)
            type("abc")
            waitForPolish(root.Window.window)
            mouseClick(warning())
            verify(warning().checked)
            fields()[0].forceActiveFocus()
            type("secret")
            waitForPolish(root.Window.window)
            named("Cancel").forceActiveFocus(Qt.TabFocusReason)
            mouseClick(named("Cancel"))
            compare(spy.count, 1)
            verify(!setup.creating)
            verify(named("Create a profile").activeFocus)
            // Nothing was kept.
            keyClick(Qt.Key_Return)
            compare(handle.text, "")
            verify(!handle.canUndo)
            verify(!warning().checked)
            verify(fields()[0].isEmpty())
            // The password fields have no Undo at all.
            fields()[0].forceActiveFocus()
            keyClick(Qt.Key_Z, Qt.ControlModifier)
            verify(fields()[0].isEmpty())
            compare(problems(), [])
        }

        function test_confirmedPasswordWarning() {
            open(true)
            const page = all(item => item instanceof CreateProfilePage)[0]
            verify(!page.confirmedPasswordWarning())
            verify(warning().activeFocus)
            keyClick(Qt.Key_Space)
            verify(page.confirmedPasswordWarning())
            compare(problems(), [])
        }

        function test_missingTick_data() {
            return [{ tag: "button" }, { tag: "enter" }]
        }
        function test_missingTick(data) {
            open(true)
            const box = warning()
            verify(!box.checked && !box.Accessible.checked)
            compare(box.Accessible.role, Accessible.CheckBox)
            compare(box.Accessible.name, box.text)
            compare(box.text, "I know: only my password opens this profile. If I forget it, nobody can open it for me.")
            type("school")
            for (const field of fields()) {
                field.forceActiveFocus()
                type("abc")
            }
            if (data.tag === "enter")
                keyClick(Qt.Key_Return)
            else
                mouseClick(named("Create profile"))
            verify(box.activeFocus)
            compare(setup.passwords, [])
            compare(problems(), ["Please read this first"])
            compare(box.Accessible.description, problems()[0])
            mouseClick(box, box.width - 30, box.height / 2)
            verify(box.checked && box.Accessible.checked)
            compare(problems(), [])
            mouseClick(named("Pick an icon"))
            tryVerify(() => all(item => item.iconId !== undefined && item.activeFocus && item instanceof T.Button).length === 1)
            keyClick(Qt.Key_Escape)
            tryVerify(() => !setup.picking)
            verify(box.checked)
            compare(setup.handle, "school")
            fields()[1].forceActiveFocus()
            keyClick(Qt.Key_Return)
            compare(setup.passwords, ["abc"])
        }

        function test_draftColor() {
            open(true)
            const spy = spyOn("colorChosen")
            type("school")
            mouseClick(named("Pick a color"))
            waitForPolish(root.Window.window)
            verify(setup.picking)
            verify(named("Like the picture").activeFocus)
            keyClick(Qt.Key_Right)
            keyClick(Qt.Key_Return)
            compare(spy.signalArguments[0][0], "sky")
            verify(!setup.picking)
            verify(named("Pick a color").activeFocus)
            compare(setup.handle, "school")
        }

        function test_create() {
            open(true)
            const spy = spyOn("createRequested")
            type("school")
            compare(setup.handle, "school")
            keyClick(Qt.Key_Tab)
            verify(named("Pick an icon").activeFocus)
            keyClick(Qt.Key_Tab)
            verify(named("Pick a color").activeFocus)
            keyClick(Qt.Key_Tab)
            verify(named("Choose a picture").activeFocus)
            keyClick(Qt.Key_Tab)
            verify(warning().activeFocus)
            keyClick(Qt.Key_Space)
            verify(warning().checked)
            keyClick(Qt.Key_Tab)
            verify(fields()[0].activeFocus)
            type("abc d")
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Tab)
            verify(fields()[1].activeFocus)
            type("abc d")
            keyClick(Qt.Key_Return)
            compare(spy.count, 1)
            compare(spy.signalArguments[0][0], "school")
            compare(setup.passwords, ["abc d"])

            // Only once, and nothing can be changed meanwhile.
            verify(named("Creating...").visible)
            verify(!named("Cancel").enabled)
            verify(!named("Choose a picture").enabled)
            mouseClick(named("Creating..."))
            named("Handle").forceActiveFocus()
            type("x")
            compare(setup.handle, "school")
            compare(spy.count, 1)
            verify(fields()[0].isEmpty() && fields()[1].isEmpty())
            tryVerify(() => !setup.creating)
        }

        function test_refused() {
            open(true)
            mouseClick(warning())
            setup.handle = "school"
            for (const field of fields()) {
                field.forceActiveFocus()
                type("meow")
            }
            named("Create profile").forceActiveFocus(Qt.TabFocusReason)
            mouseClick(named("Create profile"))
            tryVerify(() => problems().length === 1)
            verify(problems()[0].startsWith("The profile was not created."))
            compare(setup.handle, "school")
            verify(fields()[0].activeFocus)
            // Not said again when the form is opened anew.
            named("Cancel").forceActiveFocus(Qt.TabFocusReason)
            mouseClick(named("Cancel"))
            mouseClick(named("Create a profile"))
            compare(problems(), [])
        }

        function test_handleProblems_data() {
            return [
                { tag: "empty", text: "", problem: "Type a handle.", atOnce: false },
                { tag: "only spaces", text: "  ", problem: "Type a handle.", atOnce: false },
                { tag: "too long", text: "a".repeat(33), problem: "This handle is too long.",
                  atOnce: true },
                { tag: "unusable", text: "a\tb", problem: "This handle can't be used. Try other letters.",
                  atOnce: true },
                { tag: "taken", text: "Personal", problem: "Another profile has this handle.",
                  atOnce: true }
            ]
        }
        function test_handleProblems(data) {
            open(true)
            mouseClick(warning())
            setup.handle = data.text
            compare(problems(), data.atOnce ? [data.problem] : [])
            for (const field of fields()) {
                field.forceActiveFocus()
                type("abc")
            }
            keyClick(Qt.Key_Return)
            compare(problems(), [data.problem])
            compare(setup.passwords, [])
            const handle = named("Handle")
            verify(handle.activeFocus)
            compare(handle.Accessible.description, data.problem)
            // At the field.
            waitForPolish(root.Window.window)
            const problem = all((item) => item instanceof ProblemText)[0]
            const below = Finder.placeIn(problem, setup).y
                        - Finder.placeIn(handle, setup).y - handle.height
            verify(below > 0 && below < 20)
            setup.handle = "school"
            compare(problems(), [])
        }

        function test_passwordProblems() {
            open(true)
            mouseClick(warning())
            named("Handle").forceActiveFocus()
            setup.handle = "school"
            keyClick(Qt.Key_Return)
            compare(problems(), ["Type a password."])
            verify(fields()[0].activeFocus)
            type("abc")
            compare(problems(), [])
            keyClick(Qt.Key_Return)
            compare(problems(), ["The passwords are not the same."])
            verify(fields()[1].activeFocus)
            compare(fields()[1].Accessible.description,
                    "Type the password again. The passwords are not the same.")
            type("abd")
            compare(problems(), [])
            keyClick(Qt.Key_Return)
            compare(problems(), ["The passwords are not the same."])
            keyClick(Qt.Key_Backspace)
            type("c")
            keyClick(Qt.Key_Return)
            compare(problems(), [])
            compare(setup.passwords, ["abc"])
        }

        function test_picture_data() {
            return [
                { tag: "too large", problem: CreateProfilePage.PictureProblem.TooLarge,
                  text: "This picture is too large. Choose another one." },
                { tag: "unreadable", problem: CreateProfilePage.PictureProblem.Unreadable,
                  text: "Wakaba can't open this picture. Choose another one." }
            ]
        }
        function test_picture(data) {
            open(true)
            const pictures = all((item) => item instanceof RoundedPicture)
            compare(pictures.length, 1)
            mouseClick(named("Choose a picture"))
            for (const picture of pictures)
                verify(String(picture.source).endsWith("general.svg"))
            setup.pictureProblem = data.problem
            compare(problems(), [data.text])
        }

        // Tab reaches every control and comes back.
        function test_tabKey_data() {
            return [{ tag: "first start", creating: false }, { tag: "create", creating: true }]
        }
        function test_tabKey(data) {
            open(data.creating)
            const wanted = all((item) => item.activeFocusOnTab)
            wanted[0].forceActiveFocus(Qt.TabFocusReason)
            for (const item of wanted) {
                verify(item.activeFocus, item.Accessible.name)
                keyClick(Qt.Key_Tab)
            }
            verify(wanted[0].activeFocus)
        }

        // What gets the focus in a low window is scrolled into view.
        function test_lowWindow() {
            open(true)
            setup.width = 900
            setup.height = 400
            waitForPolish(root.Window.window)
            for (const name of ["Cancel", "Handle", "Create profile"]) {
                const control = named(name)
                control.forceActiveFocus(Qt.TabFocusReason)
                const place = Finder.placeIn(control, setup)
                verify(place.y >= 45 && place.y + place.height <= setup.height, name)
            }
            for (const text of all((item) => item instanceof UiText)) {
                const place = Finder.placeIn(text, setup)
                verify(place.x >= 0 && place.x + text.contentWidth <= setup.width + 1, text.text)
            }
        }

        function test_layout() {
            open(true)
            // SetupView gets the space below the window's top row.
            setup.height = 900 - 49
            waitForPolish(root.Window.window)
            // The password section follows the handle and shares its left edge.
            const headings = all((item) => item instanceof LeafHeading)
            verify(Finder.placeIn(headings[1], setup).y > Finder.placeIn(named("Handle"), setup).bottom)
            const password = all(item => item instanceof PasswordField)[0]
            compare(Finder.placeIn(named("Handle"), setup).x, Finder.placeIn(password, setup).x)
            fuzzyCompare(Finder.centerY(named("Pick an icon"), setup),
                         Finder.centerY(named("Choose a picture"), setup), 0.51)
            fuzzyCompare(Finder.centerY(named("Create profile"), setup),
                         Finder.centerY(named("Cancel"), setup), 0.51)
            const labels = all(item => item instanceof FieldLabel)
            compare(labels.length, 4)
            const fields = [named("Handle"), named("Choose a picture"), password,
                            all(item => item instanceof PasswordField)[1]]
            for (let i = 0; i < labels.length; ++i) {
                const label = Finder.placeIn(labels[i], setup)
                compare(label.x, Finder.placeIn(headings[0], setup).x)
                verify(label.right <= Finder.placeIn(fields[i], setup).x)
            }
            verify(Finder.placeIn(named("Cancel"), setup).bottom <= 900 - 49)
            compare(Finder.placeIn(named("Create profile"), setup).x,
                    Finder.placeIn(headings[1], setup).x)
            compare(all(item => item instanceof LeafPane).length, 1)
            for (const pane of all((item) => item instanceof LeafPane)) {
                const box = Finder.all(pane, (item) => item instanceof LeafText)[0]
                fuzzyCompare(Finder.centerX(box, setup), Finder.centerX(pane, setup), 0.51)
            }
        }
    }
}
