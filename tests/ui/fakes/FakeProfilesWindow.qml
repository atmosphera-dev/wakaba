// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui
import Wakaba.Window

// The real window of the profiles, with fake encryption and a made-up page.
ProfilesWindow {
    id: window

    readonly property FakeProfiles fake: FakeProfiles {}

    controller: fake.controller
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
