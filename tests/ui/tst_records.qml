// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

import "Finder.js" as Finder
import "qrc:/qt/qml/Wakaba/Ui/Records.js" as Records

Item {
    id: root

    width: 1294
    height: 794

    Component {
        id: pageComponent

        FakeRecords {
            width: root.width
            height: root.height
        }
    }
    Component {
        id: spyComponent

        SignalSpy {}
    }

    TestCase {
        name: "Records"
        when: windowShown

        property FakeRecords page

        function open(site, width, height) {
            page = createTemporaryObject(pageComponent, root, { width: width ?? root.width,
                                                                height: height ?? root.height })
            verify(page)
            if (site)
                page.choose(site)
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
        // The control the keyboard works on.
        function focusedName() {
            return root.Window.activeFocusItem?.Accessible.name
        }
        function sites() {
            return all((item) => item instanceof SiteRow).map((row) => row.site)
        }
        function revealText(text) {
            const area = all((item) => item instanceof ScrollArea)[0]
            tryVerify(() => {
                const place = Finder.placeIn(text, page)
                if (place.x >= -0.51 && place.x + place.width <= page.width + 0.51)
                    return true
                mouseWheel(area, area.width / 2, 20, place.x < 0 ? 120 : -120, 0)
                return false
            })
        }
        function focusRow(index) {
            all((item) => item instanceof SiteList)[0].focusSite()
            keyClick(Qt.Key_Home)
            for (let row = 0; row < index; ++row)
                keyClick(Qt.Key_Down)
            waitForPolish(root.Window.window)
        }

        function test_words_data() {
            const english = Qt.locale("en_US")
            const page = (title, address) => ({ title: title, address: address })
            const one = page("One", "https://a.example/1")
            return [
                { tag: "no page", got: Records.historyText([]), text: "" },
                { tag: "unknown pages", got: Records.historyText(undefined), text: "" },
                { tag: "one page", got: Records.historyText([one]), text: "One (1 visited link)" },
                { tag: "odd title", got: Records.historyText([page("$& %1", "x")]),
                  text: "$& %1 (1 visited link)" },
                { tag: "two pages", got: Records.historyText([one, page("Two", "x")]),
                  text: "One and Two (2 visited links)" },
                { tag: "four pages", got: Records.historyText([one, one, one, one]),
                  text: "4 visited links\nOne\nOne\nOne\nOne" },
                { tag: "no title", got: Records.pageName(page("", "https://a.example/1")),
                  text: "a.example/1" },
                { tag: "unknown cookies", got: Records.cookiesText(undefined), text: "" },
                { tag: "no cookies", got: Records.cookiesText(0), text: "No cookies" },
                { tag: "one cookie", got: Records.cookiesText(1), text: "1 cookie" },
                { tag: "cookies", got: Records.cookiesText(3), text: "3 cookies" },
                { tag: "unknown size", got: Records.sizeText(undefined, english), text: "" },
                { tag: "size", got: Records.sizeText(1240000, english), text: "1.2 MB" },
                { tag: "unknown day", got: Records.dayText(undefined, english), text: "" },
                { tag: "day", got: Records.dayText(new Date(2026, 11, 23, 10, 30), english),
                  text: "Dec 23" },
                { tag: "unknown time", got: Records.timeText(new Date(NaN), english), text: "" },
                { tag: "time",
                  got: Records.timeText(new Date(2026, 11, 23, 10, 30), english).replace(/\s/, " "),
                  text: "10:30 AM" }
            ]
        }
        function test_words(data) {
            compare(data.got, data.text)
        }

        function test_hosts() {
            const pages = (...addresses) => addresses.map((address) => ({ title: "", address: address }))
            compare(Records.hostOf("https://user@en.a.example:8080/x?y#z"), "en.a.example")
            compare(Records.hostOf("http://[::1]:80/"), "[::1]")
            compare(Records.hostOf("about:blank"), "")
            compare(Records.hostsOf(pages("https://a.example/1", "https://a.example/2"), "a.example"), [])
            compare(Records.hostsOf(pages("https://en.a.example/"), "a.example"), ["en.a.example"])
            compare(Records.hostsOf(pages("https://en.a.example/", "https://a.example/"), "a.example"),
                    ["en.a.example", "a.example"])
            compare(Records.hostsOf(undefined, "a.example"), [])
        }

        // Looking at a record asks for nothing outside.
        function test_choose() {
            open()
            verify(texts().includes("Pick a site to see what is kept about it."))
            mouseClick(control("wikipedia.org"))
            compare(page.chosenSite, "wikipedia.org")
            waitForPolish(root.Window.window)
            const expanded = all(item => item instanceof SiteRow && item.chosen)[0]
            const details = Finder.all(expanded, item => item instanceof SiteDetails)[0]
            verify(details && details.height > 0)
            compare(Finder.placeIn(details, expanded).y, expanded.headerHeight)
            compare(texts().filter(text => text === "wikipedia.org").length, 1)
            compare(all(item => item instanceof ListView)[0].width, page.width)
            verify(Finder.all(expanded, item => item instanceof Rectangle && item.border.width > 0
                              && item.height >= expanded.height).length > 0)
            verify(Finder.placeIn(control("Forget all sites"), page).y
                   > Finder.placeIn(expanded, page).bottom)
            verify(texts().includes("One record for en.wikipedia.org and ru.wikipedia.org."))
            verify(texts().includes("Volcano and Lava (2 visited links)"))
            verify(texts().includes("3 cookies"))
            verify(texts().some((text) => text.startsWith("Wakaba will forget all of this on Dec 30 at")))
            // Next to its name counts as well.
            focusRow(3)
            const row = all(item => item instanceof SiteRow && item.site === "atlas.example")[0]
            mouseClick(row, row.width / 2 + 40, 10)
            compare(page.chosenSite, "atlas.example")
        }

        // Of what isn't known there is no word.
        function test_unknown() {
            open()
            page.fakeRecords.addUnknown("mystery.example")
            tryVerify(() => sites().includes("mystery.example"))
            page.choose("mystery.example")
            for (const title of ["History", "Cookies", "Saved data", "Sign-ins", "Site icon", "Cache"])
                verify(!texts().includes(title), title)
            verify(!texts().some((text) => /undefined|null|Invalid|NaN|will forget/.test(text)))
            // It can be forgotten all the same.
            compare(all((item) => item instanceof LeafButton
                                  && item.text === "Forget mystery.example").length, 1)
        }

        function test_forgetOne_data() {
            return [{ tag: "in the list", inList: true }, { tag: "beside it", inList: false }]
        }
        function test_forgetOne(data) {
            open("fieldbook.example")
            const spy = spyOn("forgetConfirmed")
            focusRow(1)
            const forget = all((item) => item.Accessible.name === "Forget wikipedia.org")
            if (data.inList) {
                mouseClick(forget[0])
            } else {
                mouseClick(control("wikipedia.org"))
                waitForPolish(root.Window.window)
                const action = all((item) => item instanceof LeafButton
                                         && item.text === "Forget wikipedia.org")[0]
                action.forceActiveFocus(Qt.TabFocusReason)
                waitForPolish(root.Window.window)
                mouseClick(action)
            }
            compare(page.chosenSite, "wikipedia.org")
            verify(texts().includes("Forget wikipedia.org?"))
            // Nothing happens before the answer, and the safe one is first.
            compare(spy.count, 0)
            verify(control("Keep site").visualFocus)
            keyClick(Qt.Key_Return)
            compare(page.question, SiteRecordsPage.Question.None)
            compare(spy.count, 0)
            compare(focusedName(), "wikipedia.org")

            keyClick(Qt.Key_Delete)
            verify(control("Keep site").visualFocus)
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Return)
            compare(spy.count, 1)
            compare(spy.signalArguments[0][0], "wikipedia.org")
            // It is there until it is really gone.
            verify(sites().includes("wikipedia.org"))
            verify(control("Forgetting...").visible)
            keyClick(Qt.Key_Escape)
            page.ask("wikipedia.org")
            compare(page.question, SiteRecordsPage.Question.ForgetSite)
            tryVerify(() => !sites().includes("wikipedia.org"))
            tryCompare(page, "chosenSite", "")
            verify(!texts().some((text) => text.includes("wikipedia")))
            // The keyboard goes on in the list.
            verify(sites().includes(focusedName()), focusedName())
        }

        // The next one can be picked and confirmed while the first is still in work.
        function test_forgetSeveral() {
            open()
            const spy = spyOn("forgetConfirmed")
            page.ask("wikipedia.org")
            page.forgetConfirmed("wikipedia.org")
            waitForPolish(root.Window.window)
            compare(page.chosenProgress, ForgetQuestion.Progress.Working)
            mouseClick(control("Forget fieldbook.example"))
            compare(page.chosenSite, "fieldbook.example")
            verify(texts().includes("Forget fieldbook.example?"))
            compare(page.chosenProgress, ForgetQuestion.Progress.Idle)
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Return)
            compare(spy.count, 2)
            compare(page.chosenProgress, ForgetQuestion.Progress.Working)
            const forgetting = all((item) => item instanceof SiteRow && item.forgetting)
                               .map((row) => row.site)
            compare(forgetting.sort(), ["fieldbook.example", "wikipedia.org"])
            tryVerify(() => !sites().includes("wikipedia.org") && !sites().includes("fieldbook.example"))
            compare(sites().length, 2)
        }

        // Only while the mouse is on its way.
        function test_rowsAreHeld() {
            open()
            verify(!page.rowsHeld)
            const list = all((item) => item instanceof ListView)[0]
            mouseMove(list, 200, 300)
            tryVerify(() => page.rowsHeld)
            mouseMove(list, 210, 310)
            verify(page.rowsHeld)
            tryVerify(() => !page.rowsHeld, 8000)
            // Most of all on the button.
            const forget = control("Forget fieldbook.example")
            mouseMove(forget, 10, 10)
            tryVerify(() => page.rowsHeld)
            mouseMove(root, root.width - 1, 0)
            tryVerify(() => !page.rowsHeld, 2000)
        }

        function test_escapeKeeps() {
            open("wikipedia.org")
            page.ask("wikipedia.org")
            keyClick(Qt.Key_Escape)
            compare(page.question, SiteRecordsPage.Question.None)
            compare(page.fakeRecords.rowCount(), 4)
        }

        function test_failure() {
            open()
            page.ask("skyclub.example")
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Space)
            tryVerify(() => texts().includes("Wakaba could not forget everything. Try again."))
            verify(sites().includes("skyclub.example"))
            verify(all((item) => item instanceof LeafButton && item.text === "Forget skyclub.example")[0])
            // It is not said of another site.
            page.ask("atlas.example")
            verify(!texts().includes("Wakaba could not forget everything. Try again."))
            verify(control("Keep site").visualFocus)
        }

        function test_pendingRow_data() {
            return [{ tag: "wide", width: 1294 }, { tag: "narrow", width: 754 }]
        }
        function test_pendingRow(data) {
            open("wikipedia.org", data.width, 600)
            page.forgettingSites = ["wikipedia.org"]
            page.progress = ForgetQuestion.Progress.Working
            focusRow(1)
            const pending = all((item) => item instanceof SiteRow)
                            .find((row) => row.site === "wikipedia.org")
            verify(pending)
            verify(pending.forgetting)
            const status = Finder.all(pending, (item) => item instanceof UiText
                                      && item.visible && item.text === "Forgetting...")
            compare(status.length, 1)
            const place = Finder.placeIn(status[0], page)
            verify(place.x >= 0 && place.x + place.width <= page.width)
            verify(sites().includes("wikipedia.org"))
            focusRow(3)
            const atlas = all((item) => item instanceof SiteRow)
                          .find((row) => row.site === "atlas.example")
            verify(atlas)
            verify(!atlas.forgetting)
            page.forgettingAll = true
            verify(all((item) => item instanceof SiteRow).every((row) => row.forgetting))
            for (let index = 0; index < 4; ++index) {
                focusRow(index)
                verify(all((item) => item instanceof SiteRow).every((row) => row.forgetting))
            }
        }

        function test_forgetAll() {
            open("wikipedia.org")
            const spy = spyOn("forgetAllConfirmed")
            const list = all(item => item instanceof ListView)[0]
            list.positionViewAtEnd()
            waitForPolish(root.Window.window)
            verify(Finder.placeIn(control("Forget all sites"), page).bottom <= page.height)
            mouseClick(control("Forget all sites"))
            verify(texts().includes("Forget all sites?"))
            verify(control("Keep sites").visualFocus)
            keyClick(Qt.Key_Space)
            compare(focusedName(), "Forget all sites")
            compare(spy.count, 0)
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Return)
            compare(spy.count, 1)
            tryVerify(() => sites().length === 0)
            tryVerify(() => texts().includes("No sites yet."))
            tryCompare(page, "question", SiteRecordsPage.Question.None)
            for (const text of ["Site", "Last visit", "Forget date", "Forget all sites", "Forget all sites?"])
                verify(!texts().includes(text), text)
        }

        // The site decays while it is looked at.
        function test_goneMeanwhile() {
            open("wikipedia.org")
            page.ask("wikipedia.org")
            page.fakeRecords.forget("wikipedia.org")
            tryCompare(page, "chosenSite", "")
            compare(page.question, SiteRecordsPage.Question.None)
            page.choose("atlas.example")
            page.fakeRecords.forget("fieldbook.example")
            wait(0)
            compare(page.chosenSite, "atlas.example")
        }

        function test_keyboard() {
            open()
            page.fakeRecords.addMany(200, 1)
            mouseClick(control("fieldbook.example"))
            control("fieldbook.example").forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Down)
            compare(focusedName(), "skyclub.example")
            // Moving alone doesn't change what is shown.
            compare(page.chosenSite, "fieldbook.example")
            keyClick(Qt.Key_Return)
            compare(page.chosenSite, "skyclub.example")
            keyClick(Qt.Key_Tab)
            compare(focusedName(), "Forget skyclub.example")
            keyClick(Qt.Key_End)
            compare(focusedName(), "site-200.example")
            const place = Finder.placeIn(root.Window.activeFocusItem, page)
            verify(place.y >= 45 && place.y + place.height <= page.height)
            keyClick(Qt.Key_Tab)
            keyClick(Qt.Key_Tab)
            compare(focusedName(), "Forget all sites")
            keyClick(Qt.Key_Backtab)
            keyClick(Qt.Key_Backtab)
            keyClick(Qt.Key_Home)
            compare(focusedName(), "fieldbook.example")
        }

        function test_longList() {
            open()
            page.fakeRecords.addMany(500, 1)
            waitForPolish(root.Window.window)
            // Only rows that can be seen exist.
            verify(sites().length < 40)
            const list = all((item) => item instanceof ListView)[0]
            mouseWheel(list, 100, 300, 0, -1200)
            const start = list.originY
            tryVerify(() => list.contentY > start + 100)
            tryVerify(() => !list.moving)
            page.width = 754
            wait(50)
            verify(list.contentY > list.originY + 100)
        }

        // In a small window the list starts at the top, and stays there when there is
        // less room than before.
        function test_startsAtTheTop_data() {
            return [{ tag: "small", width: 754, height: 454 },
                    { tag: "gets small", width: 1294, height: 794 }]
        }
        function test_startsAtTheTop(data) {
            open("wikipedia.org", data.width, data.height)
            page.width = 754
            page.height = 454
            const heading = all((item) => item instanceof LeafHeading)[0]
            tryVerify(() => Finder.placeIn(heading, page).y === 79)
            waitForPolish(root.Window.window)
            tryVerify(() => Finder.placeIn(heading, page).y === 79)
            control("fieldbook.example").forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Down)
            compare(focusedName(), "wikipedia.org")
            const place = Finder.placeIn(root.Window.activeFocusItem, page)
            verify(place.y >= 45 && place.y + place.height <= page.height - 102, String(place))
            // It doesn't go back there by itself.
            page.width = 800
            wait(50)
            verify(Finder.placeIn(heading, page).y < 79)
        }

        // The answers to the question are in sight, however small the window is.
        function test_answersAreInSight_data() {
            return [{ tag: "one", ask: () => page.ask("wikipedia.org"), keep: "Keep site" },
                    { tag: "all", ask: () => page.askAll(), keep: "Keep sites" }]
        }
        function test_answersAreInSight(data) {
            open("wikipedia.org", 754, 300)
            data.ask()
            const inSight = () => {
                const place = Finder.placeIn(control(data.keep), page)
                return place.y >= 45 && place.y + place.height <= page.height
            }
            tryVerify(inSight)
            // And stay there when everything has its place.
            waitForPolish(root.Window.window)
            tryVerify(inSight)
            page.height = 260
            tryVerify(inSight)
        }

        function test_manyPages() {
            open()
            page.fakeRecords.addMany(1, 60)
            wait(0)
            page.choose("site-1.example")
            waitForPolish(root.Window.window)
            verify(texts().some((text) => text.startsWith("60 visited links\nPage 1\n")))
            const forget = all((item) => item instanceof LeafButton
                                         && item.text === "Forget site-1.example")[0]
            forget.forceActiveFocus(Qt.TabFocusReason)
            const place = Finder.placeIn(forget, page)
            verify(place.y + place.height <= page.height)
        }

        function test_guest() {
            open("wikipedia.org")
            page.handle = ""
            verify(!texts().some((text) => /week|Dec 30 at|on this computer|encrypted/.test(text)))
            verify(!texts().some((text) => ["Forget date", "Dec 30"].includes(text)))
            verify(texts().includes("Dec 23"))
            verify(texts().includes("1.2 MB in memory"))
            verify(texts().includes("Wakaba will forget all of this when you close this window."))
        }

        function test_layout_data() {
            return [{ tag: "wide", width: 1294 }, { tag: "narrow", width: 754 }]
        }
        function test_layout(data) {
            open("wikipedia.org")
            page.width = data.width
            waitForPolish(root.Window.window)
            const titles = ["Last visit", "Forget date"].map(
                (title) => Finder.placeIn(all((item) => item.text === title)[0], page).x)
            for (const row of all((item) => item instanceof SiteRow)) {
                const dates = Finder.all(row, (item) => item instanceof UiText && /^Dec/.test(item.text))
                compare(dates.length, 2)
                // Under their titles.
                dates.forEach((date, i) => fuzzyCompare(Finder.placeIn(date, page).x, titles[i], 0.51))
                const name = Finder.all(control(row.site), item => item instanceof UiText)[0]
                verify(!name.truncated, name.text)
                const forget = Finder.all(row, item => item instanceof FlatButton && item.glyph === "forget"
                                              && !(item instanceof LeafButton))[0]
                fuzzyCompare(Finder.centerY(forget, row), Finder.centerY(name, row), 0.51)
                if (data.tag === "wide")
                    fuzzyCompare(Finder.centerY(name, row), row.headerHeight / 2, 1)
            }
            for (const text of all((item) => item instanceof UiText)) {
                revealText(text)
                const place = Finder.placeIn(text, page)
                verify(text.contentWidth <= text.width + 1 || text.width === 0, text.text)
                verify(place.x + place.width <= page.width + 1, text.text)
            }
        }
    }
}
