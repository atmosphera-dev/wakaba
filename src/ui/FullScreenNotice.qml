// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

Rectangle {
    id: note

    required property bool active
    required property string site
    required property int entry

    function announce() {
        if (active)
            Accessible.announce(Accessible.name, Accessible.Assertive)
    }
    function showEntry() {
        if (active) {
            lifetime.restart()
            // The site, mode and entry number can change together.
            Qt.callLater(announce)
        } else {
            lifetime.stop()
        }
    }
    onActiveChanged: showEntry()
    onEntryChanged: showEntry()
    Timer { id: lifetime; interval: 4000 }

    visible: active && lifetime.running
    implicitWidth: line.implicitWidth + 44
    implicitHeight: line.implicitHeight + 28
    radius: Theme.cardRadius
    color: "#f2102421"
    border.color: "#55ffffff"
    Accessible.role: Accessible.StaticText
    Accessible.name: qsTr("%1. Press Escape to leave full screen").arg(site)

    RowLayout {
        id: line

        anchors { fill: parent; leftMargin: 22; rightMargin: 22 }
        spacing: 20
        UiText {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            text: note.site
            elide: Text.ElideLeft
            font: Theme.paneFont
            color: "white"
            Accessible.ignored: true
        }
        Rectangle { implicitWidth: 1; implicitHeight: 24; color: note.border.color }
        RowLayout {
            spacing: 6
            UiText { text: qsTr("Press"); color: "white"; Accessible.ignored: true }
            Rectangle {
                implicitWidth: key.implicitWidth + 16
                implicitHeight: key.implicitHeight + 8
                radius: 6
                color: "transparent"
                border.color: "#99ffffff"
                UiText {
                    id: key
                    anchors.centerIn: parent
                    text: qsTr("Escape")
                    font: Theme.noticeFont
                    color: "white"
                    Accessible.ignored: true
                }
            }
            UiText { text: qsTr("to leave full screen"); color: "white"; Accessible.ignored: true }
        }
    }
}
