// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The page of one tab, with what the window keeps for it while another tab is shown.
FocusScope {
    id: tab

    required property int tabId
    // The list this tab is in.
    required property WindowTabs list
    property alias context: page.context
    // Whether it is the tab that is shown.
    property bool shown: false

    readonly property alias view: page.view
    readonly property alias livePage: reader.page
    // See Page.
    readonly property alias asking: page.asking
    property alias actionFill: page.actionFill
    // The page "not an address" is the only one without an address.
    readonly property bool notAnAddress: view.ownPage && view.shownAddress === ""
    // Where the kid is going counts before the page that is still there.
    readonly property string address: view.pendingAddress
                                      || (notAnAddress ? typed
                                                       : view.shownAddress
                                                         || view.address.toString())

    // What was typed last that is not an address. It is only kept here, for correcting.
    property string typed
    // What is being typed in the address field, and the place in the source; see
    // WindowView.
    property var draft: undefined
    property var sourcePlace: undefined

    // The page was clicked, scrolled, or got a key.
    signal used()

    function takeFocus() {
        page.takeFocus()
    }
    function retire() {
        reader.view = null
        typed = ""
        draft = undefined
        sourcePlace = undefined
        view.retire()
    }

    visible: shown
    focus: shown
    Component.onCompleted: list.setView(tabId, view)

    Page {
        id: page

        anchors.fill: parent
        focus: true
        shown: tab.shown
        onUsed: tab.used()
    }
    PageReader {
        id: reader

        view: page.view
        shown: tab.shown
    }
}
