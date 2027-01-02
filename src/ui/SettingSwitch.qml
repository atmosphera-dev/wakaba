// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// A setting that is on or off. It shows the value it is given and asks for the other
// one. A setting that can't be changed shows why.
ColumnLayout {
    id: setting

    // Where the value comes from, in the order of wakaba::SettingSource.
    enum Source {
        Default,
        Stored,
        Parent
    }

    property alias words: words.words
    property bool on: false
    property int source: SettingSwitch.Source.Default
    // Whether it can't be changed, and the reason in the words of who decided that.
    property bool locked: source === SettingSwitch.Source.Parent
    property string reason
    property int sideMargin: 16

    signal changeRequested(bool on)

    readonly property string stateText: on ? qsTr("On") : qsTr("Off")

    spacing: 0
    Layout.fillWidth: true

    RowLayout {
        spacing: 22
        Layout.leftMargin: setting.sideMargin
        Layout.rightMargin: setting.sideMargin
        Layout.topMargin: 14
        Layout.bottomMargin: 14
        Layout.minimumHeight: 34

        LeafText {
            id: words

            Layout.topMargin: 0
            Layout.alignment: Qt.AlignVCenter
        }
        T.AbstractButton {
            id: toggle

            visible: !setting.locked
            implicitWidth: Math.max(87, implicitContentWidth + 16)
            implicitHeight: Theme.control
            focusPolicy: Qt.StrongFocus
            activeFocusOnTab: true
            Layout.topMargin: -1
            Layout.bottomMargin: -1
            Accessible.role: Accessible.CheckBox
            Accessible.name: words.words
            Accessible.checkable: true
            Accessible.checked: setting.on
            Accessible.onToggleAction: click()
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
            onClicked: setting.changeRequested(!setting.on)

            background: Item {
                FocusRing {
                    visible: toggle.visualFocus
                }
            }
            contentItem: Item {
                implicitWidth: parts.implicitWidth
                implicitHeight: parts.implicitHeight

                RowLayout {
                    id: parts

                    anchors.centerIn: parent
                    spacing: 8

                    Rectangle {
                        implicitWidth: 40
                        implicitHeight: 24
                        radius: 12
                        color: setting.on ? Theme.blue
                                          : Theme.choiceBorder

                        RowLayout {
                            anchors { fill: parent; margins: 3 }
                            layoutDirection: setting.on ? Qt.RightToLeft : Qt.LeftToRight

                            Rectangle {
                                implicitWidth: 18
                                implicitHeight: 18
                                radius: 9
                                color: Theme.onDeep
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                        }
                    }
                    UiText {
                        id: stateLabel

                        text: setting.stateText
                        font: Theme.fieldLabelFont
                        color: palette.text
                        // Reserve both labels so the track stays in its column.
                        Layout.minimumWidth: Math.max(implicitWidth, Math.ceil(other.advanceWidth))
                        TextMetrics {
                            id: other
                            font: stateLabel.font
                            text: setting.on ? qsTr("Off") : qsTr("On")
                        }
                    }
                }
            }
        }
        Item {
            visible: setting.locked
            implicitWidth: 87
            implicitHeight: fixed.implicitHeight
            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("%1 %2, can't be changed").arg(words.words)
                                                             .arg(setting.stateText)

            RowLayout {
                id: fixed

                anchors.centerIn: parent
                spacing: 8

                Icon {
                    name: "lock"
                    color: palette.text
                }
                UiText {
                    text: setting.stateText
                    font: Theme.fieldLabelFont
                    color: palette.text
                }
            }
        }
    }
    Rectangle {
        visible: setting.locked
        color: Theme.notice
        radius: Theme.controlRadius
        Layout.fillWidth: true
        Layout.topMargin: 12
        Layout.preferredHeight: why.implicitHeight + 32

        ColumnLayout {
            id: why

            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
            spacing: 5

            LeafText {
                words: setting.source === SettingSwitch.Source.Parent
                       ? qsTr("Set by your parent") : qsTr("This can't be changed now")
                font: Theme.leafStrongFont
                Layout.topMargin: 0
            }
            LeafNote {
                visible: words !== ""
                words: setting.reason
                Layout.topMargin: 0
            }
        }
    }
}
