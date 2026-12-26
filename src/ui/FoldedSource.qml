// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// The source side while it is folded away: the other half of the book, with a bit
// of the page's code looking out. A click opens it again.
T.AbstractButton {
    id: strip

    // For example <h1>How volcanoes form</h1>.
    property string glimpse

    readonly property int pageEdge: 5
    readonly property int sourceEdge: 10

    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: Theme.paneLabel
    leftPadding: pageEdge + sourceEdge + 20
    rightPadding: 20
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true

    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Open source")
    Accessible.description: glimpse
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        color: Theme.sourceLabel

        Rectangle {
            width: strip.pageEdge
            height: parent.height
            color: Theme.spinePage
        }
        Rectangle {
            x: strip.pageEdge
            width: strip.sourceEdge
            height: parent.height
            color: Theme.spineSource
        }
        // Inside, because the strip touches the edges of the window.
        Item {
            anchors { fill: parent; margins: 6; leftMargin: strip.pageEdge + strip.sourceEdge + 6 }

            FocusRing {
                visible: strip.visualFocus
            }
        }
    }

    contentItem: RowLayout {
        spacing: 12

        Icon {
            name: "code"
            color: Theme.labelInk
        }
        UiText {
            text: qsTr("Source")
            font: Theme.paneFont
            color: Theme.labelInk
            Layout.topMargin: 1
        }
        UiText {
            visible: text !== ""
            text: strip.glimpse
            font: Theme.glimpseFont
            color: Theme.glimpse
            elide: Text.ElideRight
            Layout.fillWidth: true
            Layout.maximumWidth: implicitWidth
        }
        Icon {
            name: "back"
            color: Theme.labelInk
        }
    }
}
