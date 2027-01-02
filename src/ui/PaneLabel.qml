// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The heading of one side of the book, with room for buttons at its end.
Rectangle {
    id: label

    property alias glyph: icon.name
    property alias title: title.text
    // A short second word, for example the language.
    property alias kind: kind.text
    // Something else stands in place of the icon and the title, and is this wide.
    property real titleRoom: 0
    default property alias actions: actions.data
    readonly property real minimumWidth: row.Layout.minimumWidth + 2 * Theme.panePadding

    // Only a pinned heading takes room from the content. A preview covers it.
    property bool collapsible: false
    property color lineColor
    readonly property bool preview: collapsible && (strip.activeFocus || strip.resting)
    readonly property bool expanded: !collapsible || preview

    implicitHeight: collapsible ? Theme.spine / 2 : Theme.paneLabel
    z: preview ? 1 : 0

    Rectangle {
        id: face

        anchors { top: parent.top; left: parent.left; right: parent.right }
        height: label.expanded ? Theme.paneLabel : label.height
        color: label.expanded ? label.color : label.lineColor

        MouseArea {
            id: strip

            property bool resting: false

            anchors.fill: parent
            visible: label.collapsible
            hoverEnabled: true
            activeFocusOnTab: true
            Accessible.role: Accessible.Heading
            Accessible.name: qsTr("%1 bar").arg(label.title)
            Accessible.focusable: true
            Accessible.onPressAction: forceActiveFocus(Qt.TabFocusReason)
            onContainsMouseChanged: if (!containsMouse)
                resting = false
            onVisibleChanged: if (!visible)
                resting = false
            onClicked: resting = true

            Timer {
                interval: 250
                running: strip.visible && strip.containsMouse && !label.expanded
                onTriggered: strip.resting = true
            }
        }
        FocusRing {
            visible: strip.visible && strip.activeFocus
            anchors.margins: gap + thickness
        }
    }

    RowLayout {
        id: row

        visible: label.expanded
        anchors { fill: face; leftMargin: Theme.panePadding; rightMargin: Theme.panePadding }
        spacing: Theme.controlGap

        Item {
            visible: label.titleRoom > 0
            Layout.preferredWidth: label.titleRoom
        }
        Icon {
            id: icon

            visible: label.titleRoom === 0
            name: ""
            color: Theme.labelInk
        }
        UiText {
            id: title

            visible: label.titleRoom === 0
            font: Theme.paneFont
            color: Theme.labelInk
            // Capitals sit in the middle of the bar when the line is a bit lower.
            Layout.topMargin: 1
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        UiText {
            id: kind

            visible: text !== ""
            font: Theme.paneKindFont
            color: Theme.labelInk
            Layout.leftMargin: 6
        }
        Item {
            Layout.fillWidth: true
        }
        RowLayout {
            id: actions
        }
    }
}
