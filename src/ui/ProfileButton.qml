// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// One profile: its picture, its handle, and whether it is locked.
T.Button {
    id: button

    required property string handle
    required property url picture
    required property bool locked
    property bool selected: false
    property color selectedFill: Theme.deepColor(Theme.WindowKind.Profiles)

    readonly property color ink: selected ? Theme.onDeep : Theme.ink

    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    horizontalPadding: 4
    verticalPadding: 10
    text: handle
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true
    z: visualFocus ? 1 : 0

    Accessible.name: handle
    Accessible.description: stateName.text
    Accessible.selected: selected
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: Theme.controlRadius
        color: button.selected ? button.selectedFill : "transparent"

        FocusRing {
            visible: button.visualFocus
        }
    }

    contentItem: ColumnLayout {
        spacing: 0

        RoundedPicture {
            source: button.picture
            radius: Theme.profilePictureRadius
            Layout.preferredWidth: Theme.profilePicture
            Layout.preferredHeight: Theme.profilePicture
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 5
        }
        UiText {
            text: button.handle
            font: Theme.profileFont
            color: button.ink
            elide: Text.ElideRight
            Layout.maximumWidth: button.availableWidth
            Layout.preferredHeight: 21
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 2
        }
        RowLayout {
            spacing: 4
            Layout.preferredHeight: 21
            Layout.alignment: Qt.AlignHCenter

            Icon {
                name: button.locked ? "lock" : "unlock"
                size: 19
                color: button.ink
            }
            UiText {
                id: stateName

                text: button.locked ? qsTr("Locked") : qsTr("Unlocked")
                font: Theme.profileStateFont
                color: button.ink
            }
        }
    }
}
