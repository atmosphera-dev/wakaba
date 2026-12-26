// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Ui

import "Finder.js" as Finder

Item {
    id: root

    width: 1294
    height: 300

    DownloadStrip {
        id: strip

        width: parent.width
        fileName: "volcano.pdf"
        folders: ["~/Downloads", "~/Documents", "~/Desktop"]
        size: 2000000
        path: "~/Downloads/volcano.pdf"
    }
    SignalSpy {
        id: saves

        target: strip
        signalName: "saveRequested"
    }
    SignalSpy {
        id: others

        target: strip
        signalName: "otherFolderRequested"
    }
    SignalSpy {
        id: cancels

        target: strip
        signalName: "cancelRequested"
    }
    SignalSpy {
        id: stops

        target: strip
        signalName: "stopRequested"
    }
    SignalSpy {
        id: dismissals

        target: strip
        signalName: "dismissed"
    }

    TestCase {
        name: "DownloadStrip"
        when: windowShown

        function named(name) {
            return Finder.all(strip, (item) => item.Accessible.name === name)[0]
        }
        function texts() {
            return Finder.all(strip, (item) => item instanceof UiText).map((item) => item.text)
        }
        function entry(text) {
            const window = root.Window.contentItem
            return Finder.all(window, (item) => item.highlighted !== undefined && item.text === text)[0]
        }

        function init() {
            root.width = 1294
            strip.phase = DownloadStrip.Phase.Asking
            strip.fileName = ""
            strip.fileName = "volcano.pdf"
            strip.folders = ["~/Downloads", "~/Documents", "~/Desktop"]
            strip.folder = 0
            strip.size = 2000000
            for (const spy of [saves, others, cancels, dismissals])
                spy.clear()
            waitForPolish(root.Window.window)
        }

        function test_stop() {
            const height = strip.height
            verify(!named("Stop asking for this page"))
            strip.canStop = true
            waitForPolish(root.Window.window)
            compare(strip.height, height + 46)
            const centers = ["Save", "Cancel"].map((name) => Finder.centerY(named(name), strip))
            compare(centers, [28, 28])
            stops.clear()
            mouseClick(named("Stop asking for this page"))
            compare(stops.count, 1)
            compare(cancels.count, 0)
            // Only a question can be stopped.
            strip.phase = DownloadStrip.Phase.Saving
            waitForPolish(root.Window.window)
            compare(strip.height, height)
            strip.canStop = false
        }

        // A layout gives whole pixels only.
        function test_nameIsNotCutOff() {
            strip.phase = DownloadStrip.Phase.Saving
            strip.progress = 0.5
            for (const name of ["volcano.pdf", "eruption-0.mp4", "a.b", "lava.png", "minerals.zip"]) {
                strip.path = "~/Downloads/" + name
                waitForPolish(root.Window.window)
                const shown = Finder.all(strip, (item) => item instanceof UiText
                                                          && item.text === strip.path)[0]
                verify(!shown.truncated, name)
            }
            strip.path = "~/Downloads/volcano.pdf"
        }

        function test_saving() {
            verify(texts().includes("2 MB"))
            mouseClick(named("Save"))
            compare(Array.from(saves.signalArguments[0]), ["volcano.pdf", 0])
            const name = named("File name")
            mouseClick(name)
            name.selectAll()
            for (const letter of " a.pdf ")
                keyClick(letter)
            keyClick(Qt.Key_Return)
            compare(Array.from(saves.signalArguments[1]), ["a.pdf", 0])
        }

        function test_needsAName() {
            named("File name").text = "  "
            mouseClick(named("Save"))
            compare(saves.count, 0)
            verify(named("File name").activeFocus)
        }

        function test_folderWithMouse() {
            mouseClick(named("Folder"))
            tryVerify(() => entry("~/Documents"))
            waitForPolish(root.Window.window)
            mouseClick(entry("~/Documents"))
            compare(strip.folder, 1)
            tryVerify(() => !entry("~/Documents"))
            mouseClick(named("Save"))
            compare(Array.from(saves.signalArguments[0]), ["volcano.pdf", 1])
        }

        function test_otherFolder() {
            const choice = named("Folder")
            choice.forceActiveFocus(Qt.TabFocusReason)
            keyClick(Qt.Key_Space)
            tryVerify(() => entry("Choose..."))
            for (let i = 0; i < 3; ++i)
                keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Return)
            compare(others.count, 1)
            // Nothing else is chosen until there is an answer.
            compare(strip.folder, 0)
            compare(choice.currentIndex, 0)
            strip.folders = [...strip.folders, "~/School/Volcanoes"]
            strip.folder = 3
            compare(choice.currentIndex, 3)
            verify(texts().includes("~/School/Volcanoes"))
        }

        function test_progress() {
            strip.phase = DownloadStrip.Phase.Saving
            strip.progress = 0.058
            waitForPolish(root.Window.window)
            verify(texts().includes("~/Downloads/volcano.pdf"))
            verify(texts().includes("5%"))
            const bar = named("Saving")
            fuzzyCompare(bar.children[0].width, bar.width * 0.058, 0.51)
            strip.progress = -1
            verify(texts().includes("Size not known"))
            verify(!named("Save"))
            mouseClick(named("Cancel"))
            compare(cancels.count, 1)
        }

        function test_end_data() {
            return [{ tag: "saved", phase: DownloadStrip.Phase.Saved, texts: ["Saved to", "~/Downloads/volcano.pdf"] },
                    { tag: "failed", phase: DownloadStrip.Phase.Failed, texts: ["Not saved", "The disk is full."] }]
        }
        function test_end(data) {
            strip.problem = "The disk is full."
            strip.phase = data.phase
            compare(texts(), data.texts)
            verify(!named("Cancel"))
            waitForPolish(root.Window.window)
            mouseClick(named("Dismiss"))
            compare(dismissals.count, 1)
        }

        function test_unknownSize() {
            strip.size = -1
            verify(!texts().some((text) => text.includes("byte") || text.includes("MB")))
        }

        // Everything has its place in a narrow window too, on one center line.
        function test_layout_data() {
            return [{ tag: "wide", width: 1294 }, { tag: "narrow", width: 640 }]
        }
        function test_layout(data) {
            root.width = data.width
            waitForPolish(root.Window.window)
            compare(strip.height, 57)
            let end = 0
            for (const name of ["File name", "Folder", "Save", "Cancel"]) {
                const place = Finder.placeIn(named(name), strip)
                verify(place.x >= end, name)
                end = place.x + place.width
                verify(end <= strip.width, name)
                fuzzyCompare(place.y + place.height / 2, 28, 0.51)
            }
        }
    }
}
