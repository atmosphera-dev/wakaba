// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// One profile: its picture, its handle, and whether it is locked.
T.Button {
    id: button

    // How locking goes, in the order of wakaba::ProfileSession::LockProgress.
    enum LockProgress {
        Done,
        Working,
        Failed
    }

    required property string handle
    required property url picture
    required property bool locked
    // Until locking is done it is not said to be locked.
    required property int lockProgress
    property bool selected: false
    // Only the picture and the lock; the handle is told on hover.
    property bool slim: false
    property color selectedFill: Theme.deepColor(Theme.WindowKind.Profiles)

    readonly property color ink: selected ? Theme.onDeep : Theme.ink

    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    horizontalPadding: slim ? 6 : 4
    verticalPadding: slim ? 6 : 10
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
            Layout.bottomMargin: button.slim ? 3 : 5
        }
        UiText {
            visible: !button.slim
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
            Layout.preferredHeight: button.slim ? 18 : 21
            Layout.alignment: Qt.AlignHCenter

            Icon {
                name: button.locked && button.lockProgress === ProfileButton.LockProgress.Done
                      ? "lock" : "unlock"
                size: button.slim ? 18 : 19
                color: button.ink
            }
            UiText {
                id: stateName

                visible: !button.slim
                text: button.lockProgress === ProfileButton.LockProgress.Working ? qsTr("Locking...")
                    : button.lockProgress === ProfileButton.LockProgress.Failed ? qsTr("Not locked yet")
                    : button.locked ? qsTr("Locked") : qsTr("Unlocked")
                font: Theme.profileStateFont
                color: button.ink
            }
        }
    }

    Tip {
        text: button.slim ? qsTr("%1: %2").arg(button.handle).arg(stateName.text) : ""
        shown: button.hovered
    }
}
