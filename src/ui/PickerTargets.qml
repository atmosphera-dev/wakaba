// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

Flow {
    id: targets

    property string handle
    property string profileIcon
    property url profilePicture
    property string guestIcon: Theme.defaultIcon(Theme.WindowKind.Guest)
    property string noProfileIcon: Theme.defaultIcon(Theme.WindowKind.NoProfile)
    property int kind: Theme.WindowKind.Profiles
    readonly property string selected: iconFor(kind)
    readonly property string targetName: nameFor(kind)
    signal chosen()

    function iconFor(place: int): string {
        return place === Theme.WindowKind.Profiles ? profileIcon
             : place === Theme.WindowKind.Guest ? guestIcon : noProfileIcon
    }

    function nameFor(place: int): string {
        return place === Theme.WindowKind.Profiles ? handle
             : place === Theme.WindowKind.Guest ? qsTr("Guest") : qsTr("No profile")
    }

    Layout.fillWidth: true
    Layout.topMargin: 18
    spacing: 8

    Repeater {
        model: [Theme.WindowKind.Profiles, Theme.WindowKind.Guest, Theme.WindowKind.NoProfile]
        FlatButton {
            id: target

            required property int modelData
            visible: modelData !== Theme.WindowKind.Profiles || targets.handle !== ""
            width: Math.min(implicitWidth, targets.width)
            horizontalPadding: 14
            implicitHeight: 46
            text: targets.nameFor(modelData)
            Accessible.selected: modelData === targets.kind
            fill: Accessible.selected ? Theme.current : Theme.card
            edge: Accessible.selected ? Theme.blue : Theme.quietButtonBorder
            onClicked: {
                targets.kind = modelData
                targets.chosen()
            }
            contentItem: RowLayout {
                spacing: 10
                RoundedPicture {
                    source: Theme.profileImage(targets.iconFor(target.modelData), targets.profilePicture,
                                               Math.ceil(30 * Screen.devicePixelRatio))
                    radius: 6
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                }
                UiText {
                    text: target.text
                    color: target.shownInk
                    font: Theme.profileFont
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }
    }
}
