// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// The owner supplies display names, the current rule in words and the result
// of preview(text, allowing): {site, problem}. add(text, allowing) returns
// true only when the owner accepted the edit. It also owns the undo record.
ColumnLayout {
    id: settings

    required property string handle
    required property string summary
    required property list<string> allowed
    required property list<string> blocked
    required property var preview
    required property var add
    property string removedSite
    property bool removedFromAllowed: false
    property string problem
    signal removeRequested(string site, bool allowing)
    signal undoRequested()

    spacing: 0

    // See SiteListEditor. A profile that is not available has no sentence.
    function saySummary() {
        if (summary !== "" && sentence.visible)
            sentence.Accessible.announce(summary, Accessible.Polite)
    }

    LeafHeading {
        text: qsTr("Sites for %1").arg(settings.handle)
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.topMargin: 10
        implicitHeight: sentence.implicitHeight + 20
        color: Theme.current
        radius: Theme.controlRadius

        LeafText {
            id: sentence

            anchors { left: parent.left; right: parent.right; margins: 16; verticalCenter: parent.verticalCenter }
            words: "%1"
            values: [settings.summary]
            onValuesChanged: Qt.callLater(settings.saySummary)
        }
    }
    ProblemText {
        text: settings.problem
        Layout.topMargin: 8
        onTextChanged: if (text !== "") announce()
    }

    component Editor: SiteListEditor {
        id: listEditor

        Layout.fillWidth: true
        Layout.topMargin: 16
        sites: allowing ? settings.allowed : settings.blocked
        removedSite: allowing === settings.removedFromAllowed ? settings.removedSite : ""
        preview: settings.preview
        add: settings.add
        Connections {
            target: settings
            function onHandleChanged() {
                listEditor.startOver()
            }
        }
        onRemoveRequested: site => settings.removeRequested(site, allowing)
        onUndoRequested: settings.undoRequested()
    }
    Editor { allowing: true }
    Editor { allowing: false }
    LeafNote {
        words: qsTr("For example, google.com includes classroom.google.com too.")
    }
}
