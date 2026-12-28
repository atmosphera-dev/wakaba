// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T

// Chooses one of some folders, or asks for another one with the last entry.
T.ComboBox {
    id: choice

    // The folders as shown, for example ~/Downloads.
    property var folders: []
    // Which of them is chosen.
    property int folder: 0

    signal otherRequested()

    readonly property list<string> entries: [...folders, qsTr("Choose...")]

    implicitWidth: 235
    implicitHeight: Theme.addressHeight
    leftPadding: 16
    rightPadding: 34
    font: Theme.fieldFont
    model: entries
    currentIndex: folder
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true
    z: visualFocus ? 1 : 0
    Accessible.name: qsTr("Folder")
    onActivated: (index) => {
        if (index < folders.length)
            folder = index
        else
            otherRequested()
        currentIndex = Qt.binding(() => choice.folder)
    }

    contentItem: UiText {
        text: choice.folders[choice.folder] ?? ""
        font: choice.font
        elide: Text.ElideMiddle
    }
    indicator: Icon {
        anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
        name: "down"
        size: 16
    }
    background: Rectangle {
        radius: Theme.controlRadius
        color: Theme.field
        border.width: 1
        border.color: Theme.fieldBorder

        FocusRing {
            visible: choice.visualFocus
        }
    }
    delegate: T.ItemDelegate {
        id: entry

        required property int index
        required property string modelData

        width: ListView.view.width
        implicitHeight: Theme.control
        highlighted: choice.highlightedIndex === index
        text: modelData

        contentItem: UiText {
            leftPadding: 15
            rightPadding: 15
            text: entry.text
            font: choice.font
            elide: Text.ElideMiddle
        }
        background: Rectangle {
            color: entry.highlighted ? Theme.fold : "transparent"
        }
    }
    popup: T.Popup {
        y: choice.height + 2
        width: choice.width
        height: list.contentHeight + 2 * padding
        padding: 4
        margins: 4

        contentItem: ListView {
            id: list

            clip: true
            model: choice.delegateModel
            currentIndex: choice.highlightedIndex

            Scrolling {
                target: list
            }
        }
        background: Rectangle {
            radius: Theme.controlRadius
            color: Theme.field
            border.width: 1
            border.color: Theme.fieldBorder
        }
    }
}
