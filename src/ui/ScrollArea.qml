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
    // The same if it is in the content, and where: this changes whatever moves it.
    readonly property var followed: focused && Geometry.isInside(focused, holder)
                                    ? { item: focused, place: Geometry.focusRectangle(focused, holder) }
                                    : null
    property Item lastFollowed: null
    // Whether it stays in sight when the content moves: not after the kid has scrolled away
    // from it.
    property bool followsFocus: true
    property bool movedWhilePressed: false
    readonly property bool scrolledByHand: scrolling.moving || upright.pressed || lying.pressed

    // Scrolls as little as needed to show this part of the content.
    function show(start: real, length: real) {
        scrollTo(Geometry.scrolledToShow(offset, shownLength, start, length))
    }
    // The same for something in the content.
    function reveal(item: Item) {
        scrollTo(offsetToShow(Geometry.focusRectangle(item, holder)))
    }
    function scrollTo(wanted: real) {
        moveTo(within(wanted))
        noteFocus()
    }
    // The same for what has the focus, also when the kid has scrolled away from it.
    function showFocus() {
        scrolling.stopWheel()
        followsFocus = true
        keepFocusShown()
    }
    // Not while the mouse is pressed, which only gets to what is shown: it would let go of
    // something else than it pressed.
    function keepFocusShown() {
        movedWhilePressed = mouse.pressed
        if (followed && followsFocus && !mouse.pressed)
            moveTo(offsetToShow(followed.place))
    }
    function noteFocus() {
        followsFocus = !followed || offsetToShow(followed.place) === offset
    }
    function offsetToShow(place: rect): real {
        return within(Geometry.scrolledToShow(offset, shownLength,
                                              (vertical ? place.y : place.x) - focusMargin,
                                              (vertical ? place.height : place.width)
                                              + 2 * focusMargin))
    }
    function within(wanted: real): real {
        return Math.max(0, Math.min(contentLength - shownLength, wanted))
    }
    function moveTo(place: real) {
        if (vertical)
            flickable.contentY = place
        else
            flickable.contentX = place
    }

    // Room around the content for a focus ring and the scroll bar.
    readonly property int room: 5

    onFollowedChanged: {
        const item = followed?.item ?? null
        const isNew = item !== lastFollowed
        lastFollowed = item
        if (!isNew)
            keepFocusShown()
        else if (item && !mouse.pressed)
            showFocus()
        else
            followsFocus = true
    }
    onContentLengthChanged: keepFocusShown()
    onShownLengthChanged: keepFocusShown()
    onOffsetChanged: if (scrolledByHand)
        noteFocus()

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
            id: upright

            thickness: area.room
        }
        T.ScrollBar.horizontal: ThinScrollBar {
            id: lying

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
        // Not before what was pressed has got the release.
        onPressedChanged: if (!pressed && area.movedWhilePressed)
            Qt.callLater(area.keepFocusShown)
    }
    Scrolling {
        id: scrolling

        target: flickable
        sideways: !area.vertical
        // Small steps are there at once, without a movement.
        onUsed: area.noteFocus()
    }
}
