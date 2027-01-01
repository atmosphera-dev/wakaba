// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

LeafPane {
    id: picker

    property alias handle: targets.handle
    property alias profileIcon: targets.profileIcon
    property alias profilePicture: targets.profilePicture
    property alias guestIcon: targets.guestIcon
    property alias noProfileIcon: targets.noProfileIcon
    property alias kind: targets.kind
    property bool creating: false
    property string profileColor
    property string guestColor
    property string noProfileColor
    property string problem
    signal picked(int kind, string colorId)
    signal targetChosen()
    signal closeRequested()

    readonly property string choice: kind === Theme.WindowKind.Profiles ? profileColor
                                  : kind === Theme.WindowKind.Guest ? guestColor : noProfileColor
    readonly property list<string> ids: ["", ...ProfileIcons.colorIds()]
    readonly property int selected: Math.max(0, ids.indexOf(choice))
    readonly property var labels: ({
        "": qsTr("Like the picture"), sky: qsTr("Sky"), mint: qsTr("Mint"), lime: qsTr("Lime"),
        honey: qsTr("Honey"), coral: qsTr("Coral"), rose: qsTr("Rose"), violet: qsTr("Violet"),
        slate: qsTr("Slate")
    })

    function focusChoice() {
        if (visible)
            colors.itemAt(selected)?.forceActiveFocus(Qt.OtherFocusReason)
    }

    glyph: "palette"
    title: creating ? qsTr("Create a profile") : qsTr("Settings")
    Keys.onEscapePressed: closeRequested()
    onVisibleChanged: if (visible) Qt.callLater(focusChoice)
    Component.onCompleted: Qt.callLater(focusChoice)

    LeafColumn {
        anchors.fill: parent
        widest: Theme.sheetWidth

        LeafHeading {
            text: targets.targetName ? qsTr("Pick a color for %1").arg(targets.targetName) : qsTr("Pick a color")
        }
        PickerTargets {
            id: targets
            visible: !picker.creating
            onChosen: {
                grid.current = picker.selected
                picker.targetChosen()
            }
        }
        LeafText {
            words: qsTr("Choose a color for the bar and buttons. Sites keep their own colors.")
        }
        ProblemText {
            text: picker.problem
            Layout.topMargin: 12
            onTextChanged: if (text) announce()
        }
        GridLayout {
            id: grid

            property int current: picker.selected
            function moveTo(index: int) {
                if (index >= 0 && index < colors.count)
                    colors.itemAt(index)?.forceActiveFocus(Qt.TabFocusReason)
            }

            Layout.fillWidth: true
            Layout.topMargin: 24
            columns: width >= 510 ? 3 : width >= 330 ? 2 : 1
            uniformCellWidths: true
            rowSpacing: 16
            columnSpacing: 16
            Keys.onLeftPressed: moveTo(current - 1)
            Keys.onRightPressed: moveTo(current + 1)
            Keys.onUpPressed: moveTo(current - columns)
            Keys.onDownPressed: moveTo(current + columns)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                    moveTo(event.key === Qt.Key_Home ? 0 : colors.count - 1)
                    event.accepted = true
                }
            }
            Repeater {
                id: colors
                model: picker.ids
                T.Button {
                    id: tile

                    required property int index
                    required property string modelData
                    readonly property var pair: ProfileIcons.chrome(targets.selected || Theme.defaultIcon(picker.kind),
                        picker.kind === Theme.WindowKind.Profiles && !picker.profileIcon ? picker.profilePicture : "", modelData)
                    readonly property bool revealAtStart: focusReason === Qt.OtherFocusReason
                    Layout.fillWidth: true
                    Layout.preferredHeight: 130
                    padding: 14
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    activeFocusOnTab: grid.current === index
                    onActiveFocusChanged: if (activeFocus) grid.current = index
                    text: picker.labels[modelData]
                    Accessible.name: text
                    Accessible.selected: index === picker.selected
                    Keys.onReturnPressed: click()
                    Keys.onEnterPressed: click()
                    onClicked: picker.picked(picker.kind, modelData)
                    background: Rectangle {
                        color: tile.hovered ? Theme.current : Theme.card
                        radius: 12
                        border.width: tile.Accessible.selected ? 3 : 1
                        border.color: tile.Accessible.selected ? Theme.blue : Theme.quietButtonBorder
                        FocusRing { visible: tile.visualFocus; around: 12 }
                    }
                    contentItem: ColumnLayout {
                        spacing: 10
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            radius: 7
                            color: tile.pair.base
                            RowLayout {
                                anchors { fill: parent; margins: 10 }
                                spacing: 12
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignTop
                                    implicitHeight: 30
                                    radius: 6
                                    color: Theme.activeTab
                                }
                                Rectangle {
                                    Layout.alignment: Qt.AlignTop
                                    implicitWidth: 30
                                    implicitHeight: 30
                                    radius: 6
                                    color: tile.pair.deep
                                    Icon {
                                        visible: tile.Accessible.selected
                                        anchors.centerIn: parent
                                        name: "check"
                                        color: Theme.onDeep
                                    }
                                }
                            }
                        }
                        UiText {
                            Layout.alignment: Qt.AlignHCenter
                            text: tile.text
                            font: Theme.profileFont
                            Accessible.ignored: true
                        }
                    }
                }
            }
        }
        LeafButton {
            text: picker.creating ? qsTr("Cancel") : qsTr("Back to settings")
            glyph: picker.creating ? "" : "back"
            fill: "transparent"
            edge: "transparent"
            Layout.topMargin: 16
            onClicked: picker.closeRequested()
        }
    }
}
