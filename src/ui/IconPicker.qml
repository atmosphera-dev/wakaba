// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// The owner supplies the current choices and decides where to save a pick.
LeafPane {
    id: picker

    property alias handle: targets.handle
    property alias profileIcon: targets.profileIcon
    property alias profilePicture: targets.profilePicture
    property alias guestIcon: targets.guestIcon
    property alias noProfileIcon: targets.noProfileIcon
    property alias kind: targets.kind
    property bool creating: false
    property string problem
    // What went wrong with a pick is about the one it was for.
    signal targetChosen()
    readonly property alias selected: targets.selected
    readonly property alias targetName: targets.targetName

    signal picked(int kind, string iconId)
    signal pictureRequested()
    signal closeRequested()

    function selectedIndex(): int {
        for (let index = 0; index < grid.count; ++index) {
            if (grid.tileAt(index)?.Accessible.selected)
                return index
        }
        return 0
    }

    function focusChoice() {
        grid.tileAt(selectedIndex())?.forceActiveFocus(Qt.OtherFocusReason)
    }

    glyph: "picture"
    title: creating ? qsTr("Create a profile") : qsTr("Settings")
    Keys.onEscapePressed: closeRequested()
    onVisibleChanged: if (visible) Qt.callLater(focusChoice)
    Component.onCompleted: if (visible) Qt.callLater(focusChoice)

    LeafColumn {
        id: sheet

        anchors.fill: parent
        widest: 1304
        margin: 24

        LeafHeading {
            text: picker.targetName ? qsTr("Pick an icon for %1").arg(picker.targetName) : qsTr("Pick an icon")
        }
        PickerTargets {
            id: targets
            visible: !picker.creating
            onChosen: {
                grid.current = picker.selectedIndex()
                picker.targetChosen()
            }
        }
        LeafText {
            words: qsTr("With \"Like the picture\", the window takes its color from your choice.")
        }
        GridLayout {
            id: grid

            readonly property int pictureSize: 64
            readonly property int tileSize: pictureSize + 2 * 5
            readonly property int firstIcon: picker.kind === Theme.WindowKind.Profiles ? 0 : 1
            readonly property int count: firstIcon + icons.count
            property int current: 0

            function tileAt(index: int): T.Button {
                return index < firstIcon ? usual : icons.itemAt(index - firstIcon) as T.Button
            }

            function focusIcon(index: int) {
                if (index >= 0 && index < count)
                    tileAt(index)?.forceActiveFocus(Qt.TabFocusReason)
            }

            Keys.onLeftPressed: focusIcon(current - 1)
            Keys.onRightPressed: focusIcon(current + 1)
            Keys.onUpPressed: focusIcon(current - columns)
            Keys.onDownPressed: focusIcon(current + columns)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                    focusIcon(event.key === Qt.Key_Home ? 0 : count - 1)
                    event.accepted = true
                }
            }

            Layout.fillWidth: true
            Layout.minimumWidth: tileSize
            Layout.maximumWidth: Infinity
            Layout.topMargin: 16
            columns: Math.max(1, Math.min(10, Math.floor((width + columnSpacing) / (2 * pictureSize))))
            uniformCellWidths: true
            columnSpacing: 26
            rowSpacing: 18

            component Tile: T.Button {
                id: tile

                required property string iconId
                required property string label
                required property int index
                readonly property int position: index + grid.firstIcon
                // Opening settings keeps the heading in view. Keyboard moves
                // still start at the choice and reveal their destination.
                readonly property bool revealAtStart: !picker.creating && focusReason === Qt.OtherFocusReason
                Layout.alignment: Qt.AlignCenter
                Layout.preferredWidth: grid.tileSize
                Layout.preferredHeight: grid.tileSize
                focusPolicy: Qt.StrongFocus
                activeFocusOnTab: position === grid.current
                onActiveFocusChanged: if (activeFocus) grid.current = position
                hoverEnabled: true
                Accessible.name: label
                Accessible.selected: picker.selected === iconId
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                onClicked: picker.picked(picker.kind, iconId)
                background: Rectangle {
                    radius: 13
                    color: tile.Accessible.selected || tile.hovered ? Theme.current : "transparent"
                    border.width: tile.Accessible.selected ? 2 : 1
                    border.color: tile.Accessible.selected ? Theme.blue
                                  : tile.hovered ? Theme.quietButtonBorder : "transparent"
                    FocusRing { visible: tile.visualFocus }
                }
                contentItem: Item {
                    RoundedPicture {
                        anchors.centerIn: parent
                        width: grid.pictureSize
                        height: width
                        radius: 12
                        source: ProfileIcons.picture(tile.iconId || Theme.defaultIcon(picker.kind),
                                                     Math.ceil(width * Screen.devicePixelRatio))
                    }
                }
            }
            Tile {
                id: usual

                visible: grid.firstIcon === 1
                index: -1
                iconId: ""
                label: qsTr("The usual picture")
                Accessible.selected: !picker.selected || picker.selected === Theme.defaultIcon(picker.kind)
            }
            Repeater {
                id: icons
                model: ProfileIcons
                delegate: Tile {}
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
        actions: LeafButton {
            visible: picker.creating
            text: qsTr("Cancel")
            onClicked: picker.closeRequested()
        }
        ProblemText {
            text: picker.problem
            Layout.fillWidth: true
        }
    }
}
