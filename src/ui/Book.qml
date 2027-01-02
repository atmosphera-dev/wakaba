// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry

// The open book: the page on one side, its source on the other, and a line from
// the pointed element to its code. The fold between them can be moved.
Item {
    id: book

    // The page goes here; see PagePane.
    default property alias page: pagePane.page
    property alias pageActions: pagePane.headingActions
    property alias pointedBox: pagePane.pointedBox
    // Whether the pointed element can't be seen on the page. It has no box then.
    property bool pointedHidden: false
    property alias darkPage: pagePane.darkPage
    property alias sourceModel: sourcePane.sourceModel
    property alias stylesModel: sourcePane.stylesModel
    property alias pointedNode: sourcePane.pointedNode
    property alias hasPage: sourcePane.hasPage
    property alias ownPage: sourcePane.ownPage
    // While something of it is being changed, keep pointing at the same element.
    readonly property alias changing: sourcePane.changing
    // The page's share of the width. Changes when the fold is moved.
    property real ratio: Theme.pageShare
    // Which sides are shown. Without the source a strip shows where it is, unless there is only
    // room for one side: then the heading has a switch between the two.
    property bool showPage: true
    property bool pageOnly: false
    property bool showSource: true
    property bool oneSide: false
    readonly property bool thinBars: hasPage && !ownPage && !oneSide && !pageOnly
    // The code that looks out of the strip; see FoldedSource.
    property alias glimpse: folded.glimpse
    property bool connectorLines: true

    // The mouse or the keyboard is on the source of this element.
    signal pointed(int nodeId)
    // The source of this element was clicked.
    signal sourceChosen(int nodeId)
    // The source was used in any way.
    signal sourceTouched()
    // The reason is Qt.TabFocusReason when the keyboard did it.
    signal closeSourceRequested(int reason)
    signal openSourceRequested(int reason)

    // The mouse moves over the page. The source tells about itself.
    function movePointer(scenePosition: point) {
        if (pageOnly)
            return
        forgetMovement()
        aim.moveOnPage(book.mapFromItem(null, scenePosition))
    }
    // A corridor and delayed selection belong only to the page that was shown.
    function resetPointer() {
        sourcePane.resetPointer()
        aim.reset()
        forgetMovement()
    }

    // Something was chosen, anywhere. The line that the mouse was on before doesn't count
    // any more, however short its time still is.
    function forgetMovement() {
        settling.cancel()
    }

    // Whether the mouse is only passing by, on its way from the element to its source or
    // back, or to the CSS part. Then the pointed element stays, as a submenu stays open.
    readonly property bool held: aim.aiming

    PointerAim {
        id: aim

        element: joiningLine.visible ? Geometry.placed(joiningLine.from, pagePane)
                                     : Qt.rect(0, 0, 0, 0)
        gap: Theme.outlineGap + Theme.outlineWidth
        source: joiningLine.visible ? Geometry.placed(joiningLine.to, sourcePane)
                                    : Qt.rect(0, 0, 0, 0)
        lineStart: joiningLine.start
        lineEnd: joiningLine.end
        styles: Geometry.placed(sourcePane.stylesBox, sourcePane)
        onAimingChanged: if (aiming)
            book.forgetMovement()
    }
    SettlingNode {
        id: settling

        onSettled: (nodeId) => book.pointed(nodeId)
    }

    // The mouse has to stay on a line of the source before that counts, unless nothing is
    // pointed at yet. The keyboard counts at once.
    function pointInSource(nodeId: int, byMouse: bool) {
        if (byMouse && pointedNode !== 0 && nodeId !== pointedNode)
            settling.offer(nodeId, aim.rested())
        else
            settling.choose(nodeId)
    }

    // Puts the keyboard into the source, or on what opens it, whichever is there.
    function focusSource(reason: int) {
        if (oneSide)
            sideSwitch.takeKeyboard(reason)
        else if (showSource)
            sourcePane.takeKeyboard(reason)
        else
            folded.forceActiveFocus(reason)
    }

    function revealMatch() {
        sourcePane.revealMatch()
    }
    // The same, and the element stays pointed at; see SourceView.
    function showMatch() {
        // A source that was just opened has no size yet.
        halves.ensurePolished()
        sourcePane.showMatch()
    }
    // Shows this part, from 0 to 1, of an element's source in the middle.
    function followSource(nodeId: int, part: real) {
        sourcePane.follow(nodeId, part)
    }

    // See SourceView.
    function sourcePlace(): var {
        return sourcePane.place()
    }
    function goToSourcePlace(place: var) {
        halves.ensurePolished()
        sourcePane.goToPlace(place)
    }

    readonly property real available: width - spine.implicitWidth
    readonly property real pageWidth: Geometry.pageWidth(available, ratio, Theme.paneMinimum,
                                                         Theme.sourceShare)

    function setPageWidth(wanted: real) {
        ratio = Geometry.pageWidth(available, wanted / available, Theme.paneMinimum,
                                   Theme.sourceShare) / available
    }
    function resetPageWidth() {
        ratio = Theme.pageShare
    }

    RowLayout {
        id: halves

        anchors.fill: parent
        spacing: 0

        PagePane {
            id: pagePane

            visible: book.showPage
            pageOnly: book.pageOnly
            thinBar: book.thinBars
            pointing: book.showSource
            titleRoom: book.oneSide ? sideSwitch.width : 0
            Layout.preferredWidth: book.pageWidth
            Layout.fillWidth: !book.showSource
            Layout.fillHeight: true
        }
        Spine {
            id: spine

            visible: book.showPage && book.showSource
            Layout.fillHeight: true
            onDragged: (x) => book.setPageWidth(x)
            onNudged: (distance) => book.setPageWidth(book.pageWidth + distance)
            onResetWanted: book.resetPageWidth()
        }
        SourcePane {
            id: sourcePane

            visible: book.showSource
            thinBar: book.thinBars
            onlyTags: book.showPage && width > 0 && width < Theme.sourceTagsBelow
            titleRoom: book.oneSide ? sideSwitch.width : 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            onPointed: (nodeId, byMouse) => book.pointInSource(nodeId, byMouse)
            // The mouse doesn't stay on a line that moves away under it. It has to move
            // before it means one again, and only then it has to stay there.
            onPassingChanged: if (passing)
                book.forgetMovement()
            onChosen: (nodeId) => {
                book.forgetMovement()
                book.sourceChosen(nodeId)
            }
            onTouched: book.sourceTouched()
            onMoving: (scenePosition) => aim.moveOnSource(book.mapFromItem(null, scenePosition))
            held: book.held
            onWidenWanted: {
                book.resetPageWidth()
                spine.forceActiveFocus(Qt.MouseFocusReason)
            }
        }
    }

    Item {
        anchors { left: parent.left; leftMargin: Theme.panePadding; top: parent.top }
        height: Theme.paneLabel
        visible: book.oneSide && !book.pageOnly

        SideSwitch {
            id: sideSwitch

            anchors.verticalCenter: parent.verticalCenter
            showsSource: book.showSource
            onWanted: (source, reason) => source ? book.openSourceRequested(reason)
                                                 : book.closeSourceRequested(reason)
        }
    }

    FoldedSource {
        id: folded

        objectName: "foldedSource"
        anchors.right: parent.right
        visible: !book.showSource && !book.oneSide && !book.pageOnly
        width: Math.min(implicitWidth, book.width * 0.6)
        onClicked: book.openSourceRequested(visualFocus ? Qt.TabFocusReason : Qt.OtherFocusReason)
    }

    JoiningLine {
        id: joiningLine

        // PointerAim uses the visible line's geometry even when its ink is off.
        opacity: book.connectorLines ? 1 : 0

        readonly property rect from: pagePane.outlineBox
        readonly property rect to: sourcePane.matchBox

        objectName: "joiningLine"
        anchors.fill: parent
        visible: spine.visible && from.width > 0 && to.width > 0
        // Both ends sit in the middle of a two pixel border.
        start: Qt.point(pagePane.x + from.x + from.width - 1,
                        pagePane.y + from.y + from.height / 2)
        end: Qt.point(sourcePane.x + to.x + 1, sourcePane.y + to.y + to.height / 2)
        rimColor: book.darkPage ? Theme.outlineOnDark : "transparent"
        startColor: pagePane.outlineColor
    }

    HiddenNote {
        readonly property rect lines: Geometry.placed(sourcePane.matchBox, sourcePane)
        readonly property point place: Geometry.notePlace(
                                           lines, sourcePane.x + sourcePane.matchTextEnd,
                                           Theme.codeLine + 4, Qt.size(width, height),
                                           sourcePane.stylesBox.width > 0
                                           ? sourcePane.y + sourcePane.stylesBox.y
                                           : book.height)

        x: place.x
        y: place.y
        visible: sourcePane.visible && !sourcePane.onlyTags && book.pointedHidden && lines.width > 0
    }
}
