// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry

// A single list of choices. The owner decides what choosing one means.
Rectangle {
    id: column

    required property var entries
    readonly property var profiles: entries.filter(entry => entry.kind === Theme.WindowKind.Profiles)
    property bool alternatePlace: false
    readonly property var guest: entries.find(entry => entry.kind === Theme.WindowKind.Guest)
    readonly property var none: entries.find(entry => entry.kind === Theme.WindowKind.NoProfile)
    readonly property bool showGuest: Boolean(guest?.selected) !== alternatePlace
    property bool canLockAll: false
    property color selectedBorder: Theme.deepColor(Theme.WindowKind.Profiles)

    signal chosen(int kind, string name)
    signal markPressed(bool byKeyboard)
    signal addRequested()
    signal lockAllRequested()

    implicitWidth: Theme.profileColumn
    color: Theme.baseColor(Theme.WindowKind.Profiles)

    Rectangle {
        anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
        width: 1
        color: Theme.line
    }

    ColumnLayout {
        anchors { fill: parent; leftMargin: 7; rightMargin: 7; bottomMargin: 9 }
        spacing: 7

        BrandMark {
            Layout.preferredHeight: 49
            Layout.alignment: Qt.AlignHCenter
            onClicked: column.markPressed(visualFocus)
        }

        ScrollArea {
            id: area

            function revealSelection() {
                const follows = followsFocus
                for (let i = 0; i < list.count; ++i) {
                    const tile = list.itemAt(i) as ProfileButton
                    if (tile?.selected)
                        reveal(tile)
                }
                if (follows) {
                    followsFocus = true
                    keepFocusShown()
                }
            }
            onHeightChanged: Qt.callLater(revealSelection)
            onFocusedChanged: if (!focused || !Geometry.isInside(focused, rows))
                                  Qt.callLater(revealSelection)
            vertical: true
            focusMargin: Math.max(0, Math.min(Theme.profilePicture, (height - Theme.profileTile) / 2))
            contentLength: rows.implicitHeight
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.maximumHeight: contentLength
            Layout.preferredHeight: contentLength
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Profiles")

            Column {
                id: rows

                width: parent.width
                spacing: 7
                onImplicitHeightChanged: Qt.callLater(area.revealSelection)

                Repeater {
                    id: list

                    model: column.profiles
                    ProfileButton {
                        id: profile

                        required property var modelData

                        handle: modelData.name
                        picture: modelData.picture
                        passwordProfile: modelData.kind === Theme.WindowKind.Profiles
                        locked: modelData.locked
                        lockProgress: modelData.lockProgress
                        selected: modelData.selected
                        selectedBorder: column.selectedBorder
                        onClicked: column.chosen(modelData.kind, handle)
                        onSelectedChanged: if (selected)
                                               Qt.callLater(area.revealSelection)
                    }
                }
            }
        }

        FlatButton {
            glyph: "add"
            label: qsTr("Add profile")
            tip: label
            Layout.preferredWidth: Theme.profileTile
            Layout.preferredHeight: Theme.profileTile
            onClicked: column.addRequested()
        }
        Item {
            Layout.fillHeight: true
            Layout.preferredHeight: 0
        }
        ProfileButton {
            id: place

            readonly property var shown: column.showGuest ? column.guest : column.none
            readonly property var other: column.showGuest ? column.none : column.guest
            visible: !!shown
            handle: shown?.name ?? ""
            picture: shown?.picture ?? ""
            selected: shown?.selected ?? false
            selectedBorder: column.selectedBorder
            passwordProfile: false
            locked: false
            lockProgress: ProfileButton.LockProgress.Done
            placeHint: (column.alternatePlace ? qsTr("Release Alt for %1") : qsTr("Hold Alt for %1"))
                       .arg(other?.name ?? "")
            onClicked: column.chosen(shown.kind, handle)
            Accessible.onToggleAction: if (other) column.chosen(other.kind, other.name)
        }
        Rectangle {
            visible: column.profiles.length > 0
            color: Theme.line
            Layout.fillWidth: true
            Layout.preferredHeight: 1
        }
        FlatButton {
            visible: column.profiles.length > 0
            enabled: column.canLockAll
            glyph: "lock"
            label: qsTr("Lock all")
            tip: label
            Layout.preferredWidth: Theme.profileTile
            Layout.preferredHeight: Theme.profileTile
            onClicked: column.lockAllRequested()
        }
    }

    // Fade into the bar only at an edge with more profiles beyond it.
    component Fold: Rectangle {
        parent: area
        anchors.horizontalCenter: parent.horizontalCenter
        width: area.width
        height: area.focusMargin + area.room
        gradient: Gradient {
            GradientStop { position: 0; color: column.color }
            GradientStop { position: 1; color: Qt.alpha(column.color, 0) }
        }
    }
    Fold {
        anchors.top: parent.top
        anchors.topMargin: -area.room
        visible: area.offset > 0
    }
    Fold {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: -area.room
        rotation: 180
        visible: area.offset + area.height < area.contentLength
    }
}
