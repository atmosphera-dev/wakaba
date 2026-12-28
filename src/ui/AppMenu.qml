// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

// The menu of the program, which opens below the button that asks for it. What can't be
// done is not in it. It says what is wanted once it is closed, so that whatever comes
// next can have the keyboard.
PlainMenu {
    id: menu

    property bool canOpenTab: false
    property bool canOpenGuestWindow: false
    property bool canOpenNoProfileWindow: false
    property bool canOpenProfilesWindow: false
    // Whether there is a source side that can be shown and hidden, and whether it is
    // shown now.
    property bool hasSource: false
    property bool sourceShown: false
    property bool hasSettings: false

    // Whether the keyboard opened it, and goes on with what was chosen.
    property bool byKeyboard: false

    signal newTabRequested()
    signal guestWindowRequested()
    signal noProfileWindowRequested()
    signal profilesWindowRequested()
    signal sourceToggled()
    signal settingsRequested()
    signal aboutRequested()
    signal quitRequested()

    // Opens the menu at this button, or closes it.
    function toggle(button: Item, byKeyboard: bool) {
        if (visible) {
            close()
            return
        }
        parent = button
        menu.byKeyboard = byKeyboard
        open()
    }
    // The first entry that is there, or -1.
    function firstOffered(): int {
        for (let i = 0; i < count; ++i) {
            if ((itemAt(i) as MenuEntry)?.offered)
                return i
        }
        return -1
    }

    // The signal of the entry that was chosen.
    property var chosen: null
    readonly property FocusKeeper focusKeeper: FocusKeeper {}

    title: qsTr("Wakaba menu")
    x: parent ? parent.width - width : 0
    y: parent ? parent.height + 4 : 0
    // A press on the button closes the menu when it is released there.
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent
    onAboutToShow: {
        chosen = null
        focusKeeper.note(parent)
    }
    onOpened: if (byKeyboard)
        currentIndex = firstOffered()
    onClosed: {
        focusKeeper.giveBack()
        const signal = chosen
        chosen = null
        if (signal)
            signal()
    }

    MenuEntry {
        offered: menu.canOpenTab
        text: qsTr("New tab")
        glyph: "add"
        keys: "Ctrl+T"
        onTriggered: menu.chosen = menu.newTabRequested
    }
    MenuEntry {
        offered: menu.canOpenGuestWindow
        text: qsTr("New guest window")
        glyph: "guest"
        onTriggered: menu.chosen = menu.guestWindowRequested
    }
    MenuEntry {
        offered: menu.canOpenNoProfileWindow
        text: qsTr("New no-profile window")
        glyph: "noProfile"
        onTriggered: menu.chosen = menu.noProfileWindowRequested
    }
    MenuEntry {
        offered: menu.canOpenProfilesWindow
        text: qsTr("Password profiles")
        glyph: "lock"
        onTriggered: menu.chosen = menu.profilesWindowRequested
    }
    MenuLine {
        offered: menu.canOpenTab || menu.canOpenGuestWindow || menu.canOpenNoProfileWindow
                 || menu.canOpenProfilesWindow
    }
    MenuEntry {
        offered: menu.hasSource
        text: menu.sourceShown ? qsTr("Hide the source") : qsTr("Show the source")
        glyph: "code"
        onTriggered: menu.chosen = menu.sourceToggled
    }
    MenuEntry {
        offered: menu.hasSettings
        text: qsTr("Settings")
        glyph: "settings"
        onTriggered: menu.chosen = menu.settingsRequested
    }
    MenuEntry {
        text: qsTr("About Wakaba")
        glyph: "about"
        onTriggered: menu.chosen = menu.aboutRequested
    }
    MenuLine {}
    MenuEntry {
        text: qsTr("Quit")
        glyph: "quit"
        keys: "Ctrl+Q"
        onTriggered: menu.chosen = menu.quitRequested
    }
}
