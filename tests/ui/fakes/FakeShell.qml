// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui
import Wakaba.Window

// The view of a window with the real profiles, but with fake encryption and a made-up page.
// Every profile is open here as long as it is unlocked.
ShellView {
    id: window

    readonly property FakeProfiles fake: FakeProfiles {}

    function choose(id: var) {
        kind = Theme.WindowKind.Profiles
        controller.show(id)
    }

    controller: fake.controller
    welcoming: !controller.hasProfiles
    onProfileChosen: (handle) => choose(controller.idOf(handle))
    onProfileCreated: (id) => choose(id)
    onGuestChosen: kind = Theme.WindowKind.Guest
    onNoProfileChosen: kind = Theme.WindowKind.NoProfile
    onProfileCloseRequested: controller.lock()
    onLockAllRequested: fake.lockAll()
    tabs: ListModel {
        ListElement { tabId: 1; title: "Volcanoes"; loading: false }
    }
    activeTab: 1
    tabGlyphOf: () => "mountain"
    address: "https://fieldbook.example/earth/volcanoes"
    hasPage: true
    sourceModel: FakeSourceModel {
        page: "volcanoes"
    }
    stylesModel: FakeStyleModel {
        page: "volcanoes"
        nodeId: 3
    }
    backLabel: profileLocked ? "Back to " + selectedProfile : "Back to Volcanoes"

    FakePage {
        anchors.fill: parent
        name: "volcanoes"
    }
}
