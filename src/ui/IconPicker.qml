// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// The owner supplies the current choices and decides where to save a pick.
LeafPane {
    id: picker

    property string handle
    property string profileIcon
    property url profilePicture
    property string guestIcon: Theme.defaultIcon(Theme.WindowKind.Guest)
    property string noProfileIcon: Theme.defaultIcon(Theme.WindowKind.NoProfile)
    property int kind: Theme.WindowKind.Profiles
    property bool creating: false
    property string problem
    // What went wrong with a pick is about the one it was for.
    signal targetChosen()
    readonly property string selected: kind === Theme.WindowKind.Guest ? guestIcon
            : kind === Theme.WindowKind.NoProfile ? noProfileIcon : profileIcon
    readonly property string targetName: kind === Theme.WindowKind.Guest ? qsTr("Guest")
            : kind === Theme.WindowKind.NoProfile ? qsTr("No profile") : handle

    signal picked(int kind, string iconId)
    signal pictureRequested()
    signal closeRequested()

    function focusChoice() {
        for (let index = 0; index < icons.count; ++index) {
            const tile = icons.itemAt(index) as T.Button
            if (tile?.Accessible.selected) {
                tile.forceActiveFocus(Qt.TabFocusReason)
                return
            }
        }
        icons.itemAt(0)?.forceActiveFocus(Qt.TabFocusReason)
    }

    glyph: "picture"
    title: creating ? qsTr("Create a profile") : qsTr("Settings")
    Keys.onEscapePressed: closeRequested()
    onVisibleChanged: if (visible) Qt.callLater(focusChoice)
    Component.onCompleted: if (visible) Qt.callLater(focusChoice)

    LeafColumn {
        id: sheet

        anchors.fill: parent
        widest: 1220
        margin: 24

        LeafHeading {
            text: picker.targetName ? qsTr("Pick an icon for %1").arg(picker.targetName) : qsTr("Pick an icon")
        }
        Flow {
            visible: !picker.creating
            Layout.fillWidth: true
            Layout.topMargin: 18
            spacing: 8

            Repeater {
                model: [Theme.WindowKind.Profiles, Theme.WindowKind.Guest, Theme.WindowKind.NoProfile]
                FlatButton {
                    id: target

                    required property int modelData
                    readonly property string choice: modelData === Theme.WindowKind.Profiles ? picker.profileIcon
                            : modelData === Theme.WindowKind.Guest ? picker.guestIcon : picker.noProfileIcon
                    visible: modelData !== Theme.WindowKind.Profiles || picker.handle !== ""
                    width: Math.min(implicitWidth, sheet.width - 2 * sheet.sideMargin)
                    horizontalPadding: 14
                    implicitHeight: 46
                    text: modelData === Theme.WindowKind.Profiles ? picker.handle
                          : modelData === Theme.WindowKind.Guest ? qsTr("Guest") : qsTr("No profile")
                    Accessible.selected: modelData === picker.kind
                    fill: Accessible.selected ? Theme.current : Theme.card
                    edge: Accessible.selected ? Theme.blue : Theme.quietButtonBorder
                    onClicked: {
                        picker.kind = modelData
                        picker.targetChosen()
                    }
                    contentItem: RowLayout {
                        spacing: 10
                        RoundedPicture {
                            source: Theme.profileImage(target.choice, picker.profilePicture,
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
        LeafText {
            words: qsTr("The window takes its color from your choice.")
        }
        GridLayout {
            id: grid

            Layout.fillWidth: true
            Layout.topMargin: 16
            columns: Math.max(1, Math.min(10, Math.floor((width + columnSpacing) / (114 + columnSpacing))))
            uniformCellWidths: true
            columnSpacing: 8
            rowSpacing: 8

            Repeater {
                id: icons
                model: ProfileIcons
                T.Button {
                    id: tile

                    required property string iconId
                    required property string label
                    Layout.fillWidth: true
                    Layout.minimumWidth: 60
                    Layout.preferredWidth: 114
                    Layout.preferredHeight: 82
                    horizontalPadding: 6
                    focusPolicy: Qt.StrongFocus
                    activeFocusOnTab: true
                    hoverEnabled: true
                    Accessible.name: label
                    Accessible.selected: picker.selected === iconId
                    Keys.onReturnPressed: click()
                    Keys.onEnterPressed: click()
                    onClicked: picker.picked(picker.kind, iconId)
                    background: Rectangle {
                        radius: 11
                        color: tile.Accessible.selected || tile.hovered ? Theme.current : Theme.card
                        border.width: tile.Accessible.selected ? 2 : 1
                        border.color: tile.Accessible.selected ? Theme.blue : Theme.quietButtonBorder
                        FocusRing { visible: tile.visualFocus }
                    }
                    contentItem: ColumnLayout {
                        spacing: 4
                        RoundedPicture {
                            source: ProfileIcons.picture(tile.iconId, Math.ceil(50 * Screen.devicePixelRatio))
                            Layout.preferredWidth: 50
                            Layout.preferredHeight: 50
                            Layout.alignment: Qt.AlignHCenter
                        }
                        UiText {
                            id: caption
                            text: tile.label
                            font: Theme.sans(11, 600, 0)
                            color: Theme.noteInk
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                    Tip {
                        text: tile.label
                        shown: caption.truncated && (tile.hovered || tile.visualFocus)
                    }
                }
            }
        }
        LeafButton {
            visible: picker.kind === Theme.WindowKind.Profiles
            Layout.topMargin: 16
            glyph: "picture"
            text: qsTr("Or use your own picture")
            onClicked: picker.pictureRequested()
        }
        LeafNote {
            visible: picker.kind === Theme.WindowKind.Profiles && picker.handle !== ""
            words: qsTr("Others can see your picture even when %1 is locked.")
            values: [picker.handle]
        }
        LeafButton {
            visible: picker.creating
            text: qsTr("Cancel")
            Layout.topMargin: 14
            onClicked: picker.closeRequested()
        }
        ProblemText {
            text: picker.problem
            Layout.fillWidth: true
        }
    }
}
