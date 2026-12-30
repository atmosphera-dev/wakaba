// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import "Records.js" as Records
import "Geometry.js" as Geometry

// One site in the list of records: its name, when it was visited, when it will be
// forgotten, and a button to forget it now.
FocusScope {
    id: row

    required property string site
    required property int index
    required property var lastVisit
    required property var forgetDate
    property string glyph: "globe"
    // Whether its record is expanded below the name.
    property bool chosen: false
    property Component details
    property real detailLimit: 0
    readonly property real headerHeight: Math.max(76, content.implicitHeight + 24)
    readonly property bool inDetails: detail.activeFocus
    // Whether the Tab key stops here.
    property bool current: false
    // Whether it is forgotten after a while.
    property bool decays: true
    property bool forgetting: false
    // Whether the dates have to go below the name.
    property bool narrow: false
    // How far it is from the edges of the list, which it fills.
    property int sideMargin: 0
    property var language: Qt.locale()

    readonly property bool focused: nameButton.activeFocus || forgetButton.activeFocus
    readonly property real minimumWidth: Geometry.leafMinimum(
        20 + Math.max(Theme.icon + Theme.controlGap, dates.implicitWidth)
           + content.columnSpacing + forgetButton.implicitWidth)

    signal picked()
    signal forgetRequested()

    function focusName(reason: int) {
        nameButton.forceActiveFocus(reason)
    }

    implicitHeight: headerHeight + detail.height
    z: focused ? 1 : 0
    Accessible.role: Accessible.ListItem
    Accessible.name: site

    // A date with the time below it.
    component Moment: ColumnLayout {
        id: moment

        property var date

        spacing: 0
        Layout.preferredWidth: Theme.recordDate
        Layout.fillWidth: row.narrow

        UiText {
            text: Records.dayText(moment.date, row.language)
            font: Theme.profileFont
            Layout.preferredHeight: 24
            Layout.fillWidth: true
        }
        UiText {
            text: Records.timeText(moment.date, row.language)
            font: Theme.timeFont
            Layout.preferredHeight: 21
            Layout.fillWidth: true
        }
    }

    Rectangle {
        id: line

        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            topMargin: row.headerHeight - 1
            leftMargin: row.sideMargin
            rightMargin: row.sideMargin
        }
        height: 1
        color: row.chosen ? "transparent" : Theme.line
    }
    ExpandedBox {
        anchors { left: line.left; right: line.right; top: parent.top; bottom: parent.bottom }
        visible: row.chosen
        headerHeight: row.headerHeight
    }

    // The whole row can be clicked; the button in it is for the keyboard.
    Item {
        width: parent.width
        height: row.headerHeight
        TapHandler {
            onTapped: row.picked()
        }
    }
    Loader {
        id: detail

        anchors { top: line.bottom; left: line.left; right: line.right }
        active: row.chosen
        sourceComponent: row.details
        height: active ? Math.min((item as Item)?.implicitHeight ?? 0, row.detailLimit) : 0
        onLoaded: row.detailsReady()
    }
    signal detailsReady()

    GridLayout {
        id: content

        // In the middle of what is above the line.
        y: Math.floor((line.y - height) / 2)
        anchors { left: line.left; right: line.right; leftMargin: 10; rightMargin: 10 }
        columns: row.narrow ? 2 : 3
        columnSpacing: 8
        rowSpacing: 4

        T.Button {
            id: nameButton

            text: row.site
            focus: true
            implicitHeight: Theme.control
            focusPolicy: Qt.StrongFocus
            activeFocusOnTab: row.current || activeFocus
            // As wide as there is room, however long the name is.
            Layout.preferredWidth: 0
            Layout.fillWidth: true
            Accessible.name: row.site
            Accessible.selected: row.chosen
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
            onClicked: row.picked()

            background: Item {
                FocusRing {
                    visible: nameButton.visualFocus
                }
            }
            contentItem: RowLayout {
                spacing: Theme.controlGap

                Icon {
                    name: row.glyph
                }
                UiText {
                    text: row.site
                    font: Theme.profileFont
                    // The end of a domain says whose it is.
                    elide: Text.ElideLeft
                    Layout.fillWidth: true
                }
            }
        }
        RowLayout {
            id: dates

            spacing: 8
            Layout.fillWidth: row.narrow
            Layout.row: row.narrow ? 1 : 0
            Layout.column: row.narrow ? 0 : 1

            Moment {
                date: row.lastVisit
            }
            Moment {
                visible: row.decays && !row.forgetting
                date: row.forgetDate
            }
            UiText {
                visible: row.forgetting
                text: qsTr("Forgetting...")
                font: Theme.timeFont
                wrapMode: Text.Wrap
                Layout.preferredWidth: Theme.recordDate
                Layout.fillWidth: row.narrow
            }
        }
        FlatButton {
            id: forgetButton

            glyph: "forget"
            label: qsTr("Forget %1").arg(row.site)
            ink: Theme.danger
            enabled: !row.forgetting
            activeFocusOnTab: row.current || activeFocus
            Layout.preferredWidth: 42
            Layout.row: 0
            Layout.column: row.narrow ? 1 : 2
            onClicked: row.forgetRequested()
        }
    }
}
