// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

import "Finder.js" as Finder
import "qrc:/qt/qml/Wakaba/Ui/Durations.js" as Durations

Item {
    id: root

    width: 1294
    height: 794

    Component {
        id: pageComponent

        FakeSettings {
            width: root.width
            height: root.height
        }
    }
    Component {
        id: spyComponent

        SignalSpy {}
    }

    TestCase {
        name: "Settings"
        when: windowShown

        property FakeSettings page

        readonly property string sleepWords: "Lock when the computer sleeps, the screen locks or someone switches users."
        readonly property string cameraWords: "Let sites ask to use the camera."

        function open(properties) {
            page = createTemporaryObject(pageComponent, root, properties ?? {})
            verify(page)
            waitForPolish(root.Window.window)
        }

        function all(matches) {
            return Finder.all(page, matches)
        }
        function control(name) {
            const found = all((item) => item.Accessible.name === name && item instanceof T.AbstractButton)
            compare(found.length, 1, name)
            return found[0]
        }
        function texts() {
            return all((item) => item instanceof UiText)
                    .map((item) => item instanceof LeafText ? item.Accessible.name : item.text)
        }
        function spyOn(name) {
            return createTemporaryObject(spyComponent, root, { target: page, signalName: name })
        }

        function test_durationText_data() {
            return [{ minutes: 0, text: "Never" }, { minutes: 1, text: "1 minute" },
                    { minutes: 15, text: "15 minutes" }, { minutes: 60, text: "1 hour" },
                    { minutes: 90, text: "90 minutes" }, { minutes: 480, text: "8 hours" }]
                   .map((data) => Object.assign(data, { tag: data.text }))
        }
        function test_durationText(data) {
            compare(Durations.durationText(data.minutes), data.text)
        }

        function test_lockTimes() {
            open()
            compare(all(item => item instanceof ChoiceList).length, 0)
            mouseClick(control("Lock after no use"))
            waitForPolish(root.Window.window)
            const spy = spyOn("lockMinutesRequested")
            for (const time of ["1 minute", "2 minutes", "5 minutes", "10 minutes", "15 minutes",
                                "30 minutes", "1 hour", "2 hours", "4 hours", "8 hours", "Never"])
                compare(control(time).Accessible.checked, time === "15 minutes", time)
            mouseClick(control("2 hours"))
            compare(spy.signalArguments[0][0], 120)
            verify(control("2 hours").Accessible.checked)
            compare(control("Lock after no use").value, "2 hours")
            mouseClick(control("Never"))
            compare(spy.signalArguments[1][0], 0)
            mouseClick(control("Lock after no use"))
            compare(all(item => item instanceof ChoiceList).length, 0)
        }

        function test_lockTimesByKeyboard() {
            open()
            control("Lock after no use").forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Return)
            verify(control("15 minutes").visualFocus)
            keyClick(Qt.Key_Down)
            compare(page.lockMinutes, 30)
            verify(control("30 minutes").visualFocus)
            for (let i = 0; i < 6; ++i)
                keyClick(Qt.Key_Down)
            // Around the end.
            compare(page.lockMinutes, 1)
            keyClick(Qt.Key_Up)
            compare(page.lockMinutes, 0)
            // One stop for the Tab key.
            keyClick(Qt.Key_Tab)
            verify(!(root.Window.activeFocusItem.Accessible.name in { "1 minute": 0, "8 hours": 0 }))
            keyClick(Qt.Key_Backtab)
            verify(control("Never").visualFocus)
        }

        function test_switches_data() {
            return [{ tag: "with the computer", words: sleepWords, property: "lockWithComputer" },
                    { tag: "notice", words: "Show a notice when a site tries to open another page.",
                      property: "showPopupNotice" }]
        }
        function test_switches(data) {
            open()
            verify(page[data.property])
            mouseClick(control(data.words))
            verify(!page[data.property])
            verify(!control(data.words).Accessible.checked)
            verify(texts().includes("Off"))
            control(data.words).forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Space)
            verify(page[data.property])
        }

        function test_accessibleSwitchUsesTheSettingRequest() {
            open()
            const spy = spyOn("lockWithComputerRequested")
            control(sleepWords).Accessible.toggleAction()
            compare(spy.count, 1)
            verify(!page.lockWithComputer)
            verify(!control(sleepWords).Accessible.checked)
        }

        // It shows what the value is and not what was clicked.
        function test_changeThatFails() {
            open()
            const toggle = createTemporaryQmlObject(
                "import Wakaba.Ui; SettingSwitch { words: 'Words'; on: true; width: 300 }", root)
            const button = Finder.all(toggle, (item) => item instanceof T.AbstractButton)[0]
            mouseClick(button)
            verify(button.Accessible.checked)
            const list = createTemporaryQmlObject(
                "import Wakaba.Ui; ChoiceList { choices: ['a', 'b']; chosen: 0; width: 300 }", root)
            const choices = Finder.all(list, (item) => item instanceof T.AbstractButton)
            choices[0].forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Down)
            verify(choices[0].Accessible.checked && choices[0].activeFocus)
        }

        function test_noGlobalSettings() {
            open()
            compare(all((item) => item.Accessible.name === "Global settings"
                                  && item instanceof T.AbstractButton).length, 0)
            verify(texts().includes("Profile settings"))
        }

        function test_supportedProfileSettingsAndInlineFailure() {
            open({ showComputerLock: false })
            compare(all((item) => item instanceof T.AbstractButton
                                  && item.Accessible.name === sleepWords).length, 0)
            page.lockProblem = "This setting could not be saved. Try again."
            compare(texts().filter((text) => text === page.lockProblem).length, 1)
            compare(page.lockMinutes, 15)
            page.popupProblem = page.lockProblem
            compare(texts().filter((text) => text === page.lockProblem).length, 2)
            verify(page.showPopupNotice)
        }

        function test_lockedByParent() {
            open({ scope: SettingsPage.Scope.Global })
            page.groups = Qt.binding(() => page.example)
            waitForPolish(root.Window.window)
            const spy = spyOn("globalSettingRequested")
            mouseClick(control("Let sites ask to use the microphone."))
            compare(spy.signalArguments, [["microphone", false]].map((list) => spy.signalArguments[0]))
            compare(spy.signalArguments[0][0], "microphone")
            compare(spy.signalArguments[0][1], false)
            verify(!page.microphone)
            // The locked one has no switch, but its value and the reason.
            compare(all((item) => item instanceof T.AbstractButton
                                  && item.Accessible.name === cameraWords).length, 0)
            verify(all((item) => item.Accessible.name === cameraWords + " Off, can't be changed").length === 1)
            verify(texts().includes("Set by your parent"))
            verify(texts().some((text) => text.startsWith("We use this computer in the living room.")))
        }

        // Nobody blames a parent who has nothing to do with it.
        function test_lockedOtherwise() {
            open({ scope: SettingsPage.Scope.Global })
            page.groups = [{ title: "Lists", settings: [
                { key: "a", title: "A", text: "Words", on: true, locked: true,
                  source: SettingSwitch.Source.Default, reason: "The file is damaged." }] }]
            waitForPolish(root.Window.window)
            verify(texts().includes("This can't be changed now"))
            verify(texts().includes("The file is damaged."))
            verify(!texts().includes("Set by your parent"))
            verify(texts().includes("On"))
            compare(all((item) => item instanceof SettingSwitch && !item.locked).length, 0)
        }

        // The microphone setting stays put while its value changes.
        function test_focusStaysOnTheSwitch() {
            open({ scope: SettingsPage.Scope.Global })
            page.groups = Qt.binding(() => page.example)
            waitForPolish(root.Window.window)
            control("Let sites ask to use the microphone.").forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Space)
            keyClick(Qt.Key_Space)
            verify(page.microphone)
        }

        function test_withoutProfile() {
            open({ handle: "" })
            verify(!page.global)
            compare(all((item) => item.Accessible.name === "Global settings"
                                  && item instanceof T.AbstractButton).length, 0)
            verify(!texts().includes("Profile settings"))
            // Those of Guest and No profile: an icon, and how they begin.
            verify(texts().includes("Settings for Guest and No profile"))
            verify(!texts().includes("Locking") && !texts().includes("Pop-ups"))
            compare(all((item) => item instanceof T.AbstractButton).map((item) => item.Accessible.name),
                    ["Pick an icon", "Show the source beside the page"])
            page.sourceProblem = "This setting could not be saved. Try again."
            verify(texts().includes(page.sourceProblem))
        }

        function test_headingAndTimes() {
            open({ timesOpen: true })
            compare(all(item => item instanceof FlatButton && item.glyph === "close").length, 0)
            const link = control("Lock after no use")
            const last = control("Never")
            verify(all(item => item instanceof Rectangle && item.border.width > 0
                       && Finder.placeIn(link, item).y >= 0
                       && Finder.placeIn(last, item).bottom <= item.height
                       && item.height > link.height).length > 0)
        }

        function test_layout_data() {
            return [{ tag: "wide", width: 1294, height: 794 }, { tag: "narrow", width: 754, height: 400 }]
        }
        function test_layout(data) {
            open()
            page.timesOpen = true
            page.width = data.width
            page.height = data.height
            waitForPolish(root.Window.window)
            const switches = all((item) => item instanceof T.AbstractButton
                                           && item.parent.parent instanceof SettingSwitch)
            compare(switches.length, 3)
            fuzzyCompare(Finder.centerX(switches[0], page), Finder.centerX(switches[1], page), 0.51)
            fuzzyCompare(Finder.centerX(switches[1], page), Finder.centerX(switches[2], page), 0.51)
            for (const text of all((item) => item instanceof UiText)) {
                const place = Finder.placeIn(text, page)
                verify(!text.truncated, text.text)
                verify(place.x + text.contentWidth <= page.width + 1, text.text)
            }
            // Everything can be reached.
            for (const name of ["Never", "Show a notice when a site tries to open another page."]) {
                control(name).forceActiveFocus(Qt.TabFocusReason)
                const place = Finder.placeIn(control(name), page)
                verify(place.y >= 45 && place.y + place.height <= page.height, name)
            }
        }
    }
}
