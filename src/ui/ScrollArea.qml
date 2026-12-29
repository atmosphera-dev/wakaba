// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Templates as T

import "Geometry.js" as Geometry

// Shows a part of a long row or column. Focus rings around what is in it are not
// cut off, and a slim scroll bar beside it says that there is more. The mouse wheel
// and fingers on a touchpad move a row sideways.
Item {
    id: area

    default property alias content: holder.data
    property bool vertical: false
    // How long the row or column is.
    property real contentLength: 0

    readonly property real shownLength: vertical ? height : width
    readonly property real offset: vertical ? flickable.contentY : flickable.contentX

    // Room to show beside what has the focus.
    property int focusMargin: 0
    readonly property Item focused: Window.activeFocusItem

    // Scrolls as little as needed to show this part of the content.
    function show(start: real, length: real) {
        scrollTo(Geometry.scrolledToShow(offset, shownLength, start, length))
    }
    // The same for something in the content.
    function reveal(item: Item) {
        const place = Geometry.focusRectangle(item, holder)
        show((vertical ? place.y : place.x) - focusMargin,
             (vertical ? place.height : place.width) + 2 * focusMargin)
    }
    // And for what has the focus. Not while the mouse is pressed, which only gets to what is
    // shown: it would let go of something else than it pressed.
    function revealFocus() {
        if (focused && !mouse.pressed && Geometry.isInside(focused, holder))
            reveal(focused)
    }
    function scrollTo(wanted: real) {
        const to = Math.max(0, Math.min(contentLength - shownLength, wanted))
        if (vertical)
            flickable.contentY = to
        else
            flickable.contentX = to
    }

    // Room around the content for a focus ring and the scroll bar.
    readonly property int room: 5

    // Again when everything has its place, which can be after it got the focus.
    onFocusedChanged: {
        revealFocus()
        Qt.callLater(revealFocus)
    }
    onShownLengthChanged: Qt.callLater(revealFocus)

    Connections {
        target: area.focused
        ignoreUnknownSignals: true

        function onRevealRectangleChanged() {
            Qt.callLater(area.revealFocus)
        }
    }

    Flickable {
        id: flickable

        anchors { fill: parent; margins: -area.room }
        contentWidth: area.vertical ? width : area.contentLength + 2 * area.room
        contentHeight: area.vertical ? area.contentLength + 2 * area.room : height
        interactive: area.contentLength > area.shownLength
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        pixelAligned: true
        T.ScrollBar.vertical: ThinScrollBar {
            thickness: area.room
        }
        T.ScrollBar.horizontal: ThinScrollBar {
            thickness: area.room
        }

        Item {
            id: holder

            x: area.room
            y: area.room
            width: area.vertical ? area.width : area.contentLength
            height: area.vertical ? area.contentLength : area.height
        }
    }

    PressWatch {
        id: mouse

        anchors.fill: parent
    }
    Scrolling {
        target: flickable
        sideways: !area.vertical
    }
}
