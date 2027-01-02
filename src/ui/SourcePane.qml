// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// The right side of the book: the page's HTML, and under it the CSS of the
// element that is pointed at.
Rectangle {
    id: pane

    property alias sourceModel: lines.model
    property var stylesModel: null
    property alias pointedNode: lines.pointedNode
    property bool hasPage: false
    // There is only room for the tags; see SourceTags.
    property bool onlyTags: false
    // See PaneLabel.
    property alias titleRoom: label.titleRoom
    // Whether it is one of Wakaba's own pages.
    property bool ownPage: false
    property bool showSave: false
    property bool pageModified: false
    property string saveProblem
    property color actionFill: Theme.deepColor(Theme.WindowKind.Profiles)
    signal saveRequested()

    onPageModifiedChanged: if (!pageModified && showSave && visible)
        Accessible.announce(confirmation.text, Accessible.Polite)
    // Somebody is changing something of the element. It should stay the same meanwhile.
    readonly property bool changing: styles.mixing || styles.typing || lines.editing
    property alias held: lines.held
    // The element of the line under the mouse, or 0.
    readonly property alias hoveredNode: lines.hoveredNode
    // Whether the lines moved since the mouse did; see SourceView.
    readonly property alias passing: lines.passing

    signal pointed(int nodeId, bool byMouse)
    signal chosen(int nodeId)
    signal touched()
    signal moving(point scenePosition)
    // There should be room for more than the tags.
    signal widenWanted()

    // Where the CSS part is in this item's coordinates. Empty while there is none.
    readonly property rect stylesBox: styles.visible && hasPage && !onlyTags
        ? Qt.rect(content.x + styles.x, content.y + styles.y, styles.width, styles.height)
        : Qt.rect(0, 0, 0, 0)

    // The visible part of the highlighted lines in this item's coordinates.
    readonly property rect matchBox: {
        if (onlyTags)
            return hasPage ? tags.matchBox : Qt.rect(0, 0, 0, 0)
        const part = lines.matchBox
        return part.width > 0 && hasPage
             ? Qt.rect(content.x + lines.x + part.x, content.y + lines.y + part.y,
                       part.width, part.height)
             : Qt.rect(0, 0, 0, 0)
    }

    // Where the text of the first highlighted line ends in this item's coordinates.
    readonly property real matchTextEnd: content.x + lines.x + lines.matchTextEnd

    function takeKeyboard(reason: int) {
        if (onlyTags)
            tags.takeKeyboard(reason)
        else
            lines.goOnWithKeyboard(reason)
    }
    function revealMatch() {
        lines.revealMatch()
    }
    function showMatch() {
        content.ensurePolished()
        lines.showMatch()
    }
    function follow(nodeId: int, part: real) {
        lines.follow(nodeId, part)
    }
    function place(): var {
        return lines.place()
    }
    function goToPlace(place: var) {
        lines.goToPlace(place)
    }
    function resetPointer() {
        lines.passing = true
        lines.release()
    }

    // With less room the words in the heading get fewer.
    readonly property bool narrow: headingWidth < Theme.sourceNarrow
    // With Save at the end, drop the language before shortening the editing hint.
    readonly property bool compactActions: narrow && (!showSave || headingWidth < Theme.sourceWithoutKind)
    // Without what the title has more than usual.
    readonly property real headingWidth: width - Math.max(0, titleRoom - 90)
        - (showSave ? saveSlot.implicitWidth + Theme.controlGap : 0)

    color: Theme.source
    Keys.onPressed: (event) => {
        event.accepted = event.matches(StandardKey.Undo) && undo.enabled
        if (event.accepted)
            pane.sourceModel.undo()
    }

    HoverHandler {
        onHoveredChanged: if (!hovered)
            lines.release()
    }

    PaneLabel {
        id: label

        visible: !pane.onlyTags
        anchors { left: parent.left; right: parent.right; top: parent.top }
        color: Theme.sourceLabel
        glyph: "code"
        title: qsTr("Source")
        kind: pane.narrow ? "" : pane.ownPage ? "HTML / Wakaba" : "HTML"

        Icon {
            visible: hint.visible && !pane.compactActions
            name: "pencil"
            size: 17
            color: Theme.labelInk
        }
        UiText {
            id: hint

            visible: pane.hasPage && pane.headingWidth >= Theme.sourceNarrower
            text: !pane.pointedNode ? (pane.compactActions ? qsTr("Point to edit") : qsTr("Point at something to edit it"))
                  : pane.compactActions ? qsTr("Edit dotted text") : qsTr("Click dotted text to edit")
            font: pane.headingWidth < Theme.sourceSmall ? Theme.hintSmallFont : Theme.hintFont
            color: Theme.labelInk
        }
        FlatButton {
            id: undo

            visible: pane.hasPage
            enabled: pane.sourceModel?.canUndo ?? false
            glyph: pane.compactActions ? "" : "undo"
            text: qsTr("Undo")
            font: enabled ? Theme.undoFont : Theme.controlFont
            ink: Theme.undo
            onClicked: pane.sourceModel.undo()
        }
        Item {
            id: saveSlot

            // Leave Undo in place when the owner confirms the save.
            visible: pane.showSave
            implicitWidth: Math.max(save.implicitWidth, saved.implicitWidth, compact ? 0 : 88)
            implicitHeight: Theme.control
            readonly property bool compact: pane.width < Theme.sourceNarrower

            FlatButton {
                id: save

                anchors.fill: parent
                visible: pane.pageModified
                text: qsTr("Save")
                glyph: saveSlot.compact ? "" : "disk"
                fill: pane.actionFill
                ink: Theme.onDeep
                Accessible.description: pane.saveProblem
                onClicked: pane.saveRequested()
            }
            Row {
                id: saved

                anchors.centerIn: parent
                visible: !pane.pageModified
                spacing: Theme.controlGap
                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "check"
                    color: Theme.undo
                }
                UiText {
                    id: confirmation

                    text: qsTr("Saved")
                    font: Theme.controlFont
                    color: Theme.undo
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
            }
        }
    }

    ColumnLayout {
        id: content

        anchors { left: parent.left; right: parent.right; top: label.bottom; bottom: parent.bottom }
        spacing: 0
        visible: pane.hasPage && !pane.onlyTags

        ProblemText {
            text: pane.showSave ? pane.saveProblem : ""
            Layout.leftMargin: Theme.panePadding
            Layout.rightMargin: Theme.panePadding
            Layout.topMargin: 6
            onTextChanged: if (text && pane.visible)
                announce()
        }

        SourceView {
            id: lines

            Layout.fillWidth: true
            Layout.fillHeight: true
            onPointed: (nodeId, byMouse) => {
                if (!pane.changing)
                    pane.pointed(nodeId, byMouse)
            }
            onChosen: (nodeId) => pane.chosen(nodeId)
            onTouched: pane.touched()
            onMoving: (scenePosition) => pane.moving(scenePosition)
        }
        StylesView {
            id: styles

            visible: pane.stylesModel !== null && pane.stylesModel.label !== ""
            model: pane.stylesModel
            // The mouse is on a line now that was covered, and the first movement would point
            // at that. It stays as after a click, until the mouse leaves.
            onMixed: (underMouse) => {
                if (underMouse)
                    lines.keep()
            }
            Layout.fillWidth: true
            Layout.preferredHeight: implicitHeight
            Layout.maximumHeight: Math.min(implicitHeight, content.height / 2)
        }
    }

    SourceTags {
        id: tags

        anchors.fill: parent
        visible: pane.onlyTags
        // It follows every change, so it is only connected while it is seen.
        sourceModel: visible && pane.hasPage ? pane.sourceModel : null
        pointedNode: pane.pointedNode
        onPointed: (nodeId) => pane.pointed(nodeId, true)
        onChosen: (nodeId) => pane.chosen(nodeId)
        onMoving: (scenePosition) => pane.moving(scenePosition)
        onWidenWanted: pane.widenWanted()
    }
    EmptyPane {
        anchors.fill: content
        visible: !pane.hasPage && !pane.onlyTags
        color: Theme.source
        ink: Theme.sourceInk
        glyph: "code"
        title: qsTr("No page yet")
        text: qsTr("Enter an address to see the HTML here.")
        hint: qsTr("Point at a heading to find its code.")
    }
}
