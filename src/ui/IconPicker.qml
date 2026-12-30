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
        widest: 1304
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

            // Leave a lane for a name between columns, even in a narrow window.
            readonly property int pictureSize: 64
            readonly property int tileSize: pictureSize + 2
            property T.Button pointed: null
            property int current: 0

            function focusIcon(index: int) {
                if (index >= 0 && index < icons.count)
                    icons.itemAt(index)?.forceActiveFocus(Qt.TabFocusReason)
            }

            Keys.onLeftPressed: focusIcon(current - 1)
            Keys.onRightPressed: focusIcon(current + 1)
            Keys.onUpPressed: focusIcon(current - columns)
            Keys.onDownPressed: focusIcon(current + columns)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                    focusIcon(event.key === Qt.Key_Home ? 0 : icons.count - 1)
                    event.accepted = true
                }
            }

            Layout.fillWidth: true
            Layout.minimumWidth: tileSize
            Layout.topMargin: 16
            columns: Math.max(1, Math.min(10, Math.floor((width + columnSpacing) / (tileSize + columnSpacing))))
            uniformCellWidths: true
            columnSpacing: 70
            rowSpacing: 26

            Repeater {
                id: icons
                model: ProfileIcons
                T.Button {
                    id: tile

                    required property string iconId
                    required property string label
                    required property int index
                    Layout.fillWidth: true
                    Layout.minimumWidth: grid.tileSize
                    Layout.preferredWidth: grid.tileSize
                    Layout.preferredHeight: grid.tileSize
                    focusPolicy: Qt.StrongFocus
                    activeFocusOnTab: index === grid.current
                    onActiveFocusChanged: if (activeFocus) grid.current = index
                    hoverEnabled: true
                    onHoveredChanged: {
                        if (hovered)
                            grid.pointed = tile
                        else if (grid.pointed === tile)
                            grid.pointed = null
                    }
                    onVisualFocusChanged: if (visualFocus) grid.pointed = null
                    Accessible.name: label
                    Accessible.selected: picker.selected === iconId
                    Keys.onReturnPressed: click()
                    Keys.onEnterPressed: click()
                    onClicked: picker.picked(picker.kind, iconId)
                    background: Rectangle {
                        radius: 13
                        color: tile.Accessible.selected || tile.hovered ? Theme.current : "transparent"
                        border.width: tile.Accessible.selected ? 2 : 1
                        border.color: tile.Accessible.selected ? Theme.blue : tile.hovered ? Theme.quietButtonBorder : "transparent"
                        FocusRing { visible: tile.visualFocus }
                    }
                    contentItem: Item {
                        RoundedPicture {
                            anchors.centerIn: parent
                            width: grid.pictureSize
                            height: width
                            radius: 12
                            source: ProfileIcons.picture(tile.iconId, Math.ceil(width * Screen.devicePixelRatio))
                        }
                    }
                    Tip {
                        readonly property bool last: grid.columns > 1 && (tile.index + 1) % grid.columns === 0

                        text: tile.label
                        shown: grid.pointed ? grid.pointed === tile : tile.visualFocus
                        x: last ? -width - 6 : tile.width + 6
                        y: (tile.height - height) / 2
                        horizontalPadding: 3
                        verticalPadding: 5
                        implicitWidth: Math.min(grid.columnSpacing - 9, implicitContentWidth + 2 * horizontalPadding)
                        implicitHeight: implicitContentHeight + 2 * verticalPadding
                        contentItem: UiText {
                            text: tile.label.split(" ").join("\n")
                            font: Theme.sans(12, 550, -0.25)
                            color: Theme.onDeep
                            horizontalAlignment: Text.AlignHCenter
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 9
                        }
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
