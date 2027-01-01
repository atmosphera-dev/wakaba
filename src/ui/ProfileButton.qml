// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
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
    property bool passwordProfile: true
    property string placeHint
    property color selectedFill: Theme.deepColor(Theme.WindowKind.Profiles)

    readonly property color ink: selected ? Theme.onDeep : Theme.ink

    readonly property bool secured: locked && lockProgress === ProfileButton.LockProgress.Done
    readonly property string stateName: !passwordProfile ? ""
            : lockProgress === ProfileButton.LockProgress.Working ? qsTr("Locking...")
            : lockProgress === ProfileButton.LockProgress.Failed ? qsTr("Not locked yet")
            : locked ? qsTr("Locked") : qsTr("Unlocked")
    readonly property string tip: passwordProfile
            ? qsTr("%1, %2").arg(handle).arg(stateName.toLowerCase()) : handle + ". " + placeHint

    implicitWidth: Theme.profileTile
    implicitHeight: Theme.profileTile
    padding: (Theme.profileTile - Theme.profilePicture) / 2
    hoverEnabled: true
    text: handle
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true
    z: visualFocus ? 1 : 0

    Accessible.name: handle
    Accessible.description: passwordProfile ? stateName : placeHint
    Accessible.selected: selected
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: Theme.profileTileRadius
        color: button.selected ? button.selectedFill : button.hovered ? Theme.card : "transparent"
        border.width: button.hovered && !button.selected ? 1 : 0
        border.color: Theme.cardBorder

        FocusRing {
            around: Theme.profileTileRadius
            visible: button.visualFocus
        }
    }

    contentItem: RoundedPicture {
        source: button.picture
        radius: Theme.profilePictureRadius
        opacity: button.secured ? Theme.lockedPictureOpacity : 1
    }
    ProfileLock {
        anchors { right: parent.right; bottom: parent.bottom; margins: 2 }
        z: 1
        visible: button.secured
    }
    Icon {
        anchors.centerIn: parent
        z: 1
        visible: button.lockProgress === ProfileButton.LockProgress.Working
        name: "unlock"
        size: 34
        color: button.ink
    }
    Rectangle {
        anchors { right: parent.right; bottom: parent.bottom; margins: 1 }
        z: 1
        visible: button.lockProgress === ProfileButton.LockProgress.Failed
        width: 21
        height: width
        radius: width / 2
        color: Theme.danger
        border.color: Theme.card
        border.width: 1

        Icon {
            anchors.centerIn: parent
            name: "alert"
            size: 15
            color: Theme.onDeep
        }
    }

    Tip {
        x: button.width + 10
        y: (button.height - height) / 2
        text: button.tip
        shown: button.hovered || button.visualFocus
    }
}
