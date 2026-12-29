// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry

// The column with the brand and the password profiles. The model has the roles
// handle, picture, locked and lockProgress.
Rectangle {
    id: column

    property alias profiles: list.model
    // The handle of the profile whose tabs are shown.
    property string selected
    // Only pictures and icons.
    property bool slim: false
    property bool canLockAll: true

    signal profileChosen(string handle)
    signal addRequested()
    signal lockAllRequested()
    signal guestWindowRequested()
    signal noProfileWindowRequested()

    implicitWidth: slim ? Theme.profileColumnSlim : Theme.profileColumn
    color: Theme.baseColor(Theme.WindowKind.Profiles)
    readonly property Item focused: Window.activeFocusItem

    function revealFocus() {
        if (focused && Geometry.isInside(focused, items)) {
            const place = focused.mapToItem(items, 0, 0, focused.width, focused.height)
            outer.showFocused(place.y, place.height)
        }
    }
    onFocusedChanged: Qt.callLater(revealFocus)
    onHeightChanged: Qt.callLater(revealFocus)

    Rectangle {
        anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
        width: 1
        color: Theme.line
    }

    ScrollArea {
        id: outer

        anchors.fill: parent
        vertical: true
        contentLength: Math.max(height, items.Layout.minimumHeight
                                       + (column.slim ? 8 : 12))

        ColumnLayout {
            id: items

            // Between the things in it.
            readonly property int gap: column.slim ? 4 : 7

            anchors {
                left: parent.left
                right: parent.right
                leftMargin: column.slim ? 6 : 9
                rightMargin: column.slim ? 7 : 10
                bottomMargin: column.slim ? 8 : 12
            }
            height: outer.contentLength - (column.slim ? 8 : 12)
            spacing: gap

            Brand {
                slim: column.slim
                Layout.preferredHeight: 49
                Layout.alignment: Qt.AlignHCenter
            }

            RowLayout {
                spacing: Theme.controlGap
                Layout.leftMargin: column.slim ? 0 : 7
                Layout.alignment: Qt.AlignHCenter

                UiText {
                    visible: !column.slim
                    text: qsTr("Password profiles")
                    font: Theme.columnHeadingFont
                    lineHeight: 16
                    lineHeightMode: Text.FixedHeight
                    wrapMode: Text.Wrap
                    Layout.preferredHeight: lineCount * lineHeight
                    Layout.fillWidth: true
                }
                FlatButton {
                    glyph: "add"
                    label: qsTr("Add profile")
                    tip: column.slim ? label : ""
                    onClicked: column.addRequested()
                }
            }

            ScrollArea {
                id: area

                vertical: true
                contentLength: rows.implicitHeight
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: Math.min(contentLength, 60)
                Layout.preferredHeight: contentLength
                Layout.maximumHeight: contentLength
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Password profiles")

                Column {
                    id: rows

                    width: parent.width
                    spacing: items.gap

                    Repeater {
                        id: list

                        ProfileButton {
                            id: profile

                            function revealSelection() {
                                if (selected)
                                    area.show(y, height)
                            }
                            function requestReveal() {
                                if (selected)
                                    reveal.restart()
                            }
                            anchors.horizontalCenter: rows.horizontalCenter
                            width: column.slim ? Theme.profileSlim : rows.width
                            slim: column.slim
                            selected: handle === column.selected
                            onClicked: column.profileChosen(handle)
                            onVisualFocusChanged: if (visualFocus)
                                area.show(y, height)
                            onSelectedChanged: requestReveal()
                            onYChanged: requestReveal()
                            onHeightChanged: requestReveal()
                            Component.onCompleted: requestReveal()

                            // Its pending reveal cannot outlive this delegate.
                            Timer {
                                id: reveal

                                interval: 0
                                onTriggered: profile.revealSelection()
                            }
                        }
                    }
                }
            }

            FlatButton {
                visible: column.canLockAll
                glyph: "lock"
                text: column.slim ? "" : label
                label: qsTr("Lock all")
                tip: column.slim ? label : ""
                Layout.fillWidth: !column.slim
                Layout.alignment: Qt.AlignHCenter
                onClicked: column.lockAllRequested()
            }

            Item {
                Layout.fillHeight: true
            }

            Rectangle {
                color: Theme.line
                Layout.fillWidth: !column.slim
                Layout.preferredWidth: Theme.control
                Layout.preferredHeight: 1
                Layout.alignment: Qt.AlignHCenter
                Layout.bottomMargin: 12 - items.gap
            }
            FlatButton {
                glyph: "guest"
                text: column.slim ? "" : label
                label: qsTr("New guest window")
                tip: column.slim ? label : ""
                stacked: true
                horizontalPadding: 6
                verticalPadding: 6
                Layout.fillWidth: !column.slim
                Layout.alignment: Qt.AlignHCenter
                Layout.bottomMargin: 8 - items.gap
                onClicked: column.guestWindowRequested()
            }
            FlatButton {
                glyph: "noProfile"
                text: column.slim ? "" : label
                label: qsTr("New no-profile window")
                tip: column.slim ? label : ""
                stacked: true
                horizontalPadding: 6
                verticalPadding: 6
                Layout.fillWidth: !column.slim
                Layout.alignment: Qt.AlignHCenter
                onClicked: column.noProfileWindowRequested()
            }
        }
    }
}
