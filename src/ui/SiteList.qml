// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import "Geometry.js" as Geometry

// The sites Wakaba remembers, with what there is to say above them and a button to
// forget all of them below. For the roles of the model see SiteRecord.
//
// With the keyboard: Up, Down, Home and End move from site to site, Enter and Space
// show its record, Delete asks to forget it.
Item {
    id: view

    property alias records: list.model
    // The site whose record is shown, or empty.
    property string chosenSite
    property int chosenIndex: -1
    onChosenIndexChanged: if (chosenIndex >= 0)
        list.currentIndex = chosenIndex
    property Component details
    property Component question
    property bool askingAll: false
    // The profile, or empty in a guest window.
    property string handle
    // Gives the icon of a site.
    property var glyphOf: (site) => "globe"
    property list<string> forgettingSites
    property bool forgettingAll: false
    property string problem
    property bool loading: false
    // Whether the kid is on the way to a row with the mouse. Meanwhile none should move. Who only
    // rests there wants to see what is true.
    readonly property bool rowsHeld: pointer.hovered && aiming.running

    signal siteChosen(string site)
    signal forgetRequested(string site)
    signal forgetAllRequested()

    readonly property bool guest: handle === ""
    readonly property bool narrow: width < 520
    readonly property real minimumWidth: Math.max(
        Geometry.leafMinimum(Math.max(forgetAll.implicitWidth,
            (guest ? 1 : 2) * Theme.recordDate + 42 + (guest ? 1 : 2) * 8 + 20)),
        (list.currentItem as SiteRow)?.minimumWidth ?? 0)

    // Brings the keyboard back to the list, or to the button below it.
    function focusSite() {
        // A row that was just removed is still there until then.
        list.forceLayout()
        const row = list.currentItem as SiteRow
        if (row)
            row.focusName(Qt.TabFocusReason)
        else
            list.forceActiveFocus(Qt.TabFocusReason)
    }
    function focusForgetAll() {
        forgetAll.forceActiveFocus(Qt.TabFocusReason)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ListView {
            id: list

            function reveal(row: int) {
                const entry = itemAtIndex(row) as SiteRow
                if (entry && entry.height > height)
                    positionViewAtIndex(row, ListView.Beginning)
                else
                    positionViewAtIndex(row, ListView.Contain)
                scrolled = !atYBeginning
            }
            function revealAnswers(entry: SiteRow) {
                if (entry?.inDetails) {
                    contentY = entry.y + entry.height - height
                    scrolled = !atYBeginning
                }
            }

            function goTo(row: int, reason: int) {
                if (count === 0)
                    return
                scrolling.stopWheel()
                const to = Math.max(0, Math.min(count - 1, row))
                if (to === 0)
                    positionViewAtBeginning()
                else
                    reveal(to)
                // The focus goes first. The list would move it too, but without a reason,
                // and then no ring is shown.
                const item = itemAtIndex(to) as SiteRow
                item?.focusName(reason)
                currentIndex = to
                scrolled = !atYBeginning
            }

            readonly property int side: Math.max(Geometry.leafMargin(view.width),
                                                 Math.round((width - Theme.sheetWidth) / 2))

            // Whether the kid scrolled away from the start. Until then the list stays
            // there, also when the texts above the sites need another line.
            property bool scrolled: false

            function stayAtStart() {
                if (!scrolled)
                    positionViewAtBeginning()
            }

            onOriginYChanged: Qt.callLater(stayAtStart)
            onMovementEnded: scrolled = !atYBeginning
            Scrolling {
                id: scrolling

                target: list
                onUsed: list.scrolled = moving || !list.atYBeginning
                onMovingChanged: if (!moving)
                    list.scrolled = !list.atYBeginning
            }

            visible: !view.askingAll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            pixelAligned: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            // It only scrolls when the kid goes to a row.
            highlightFollowsCurrentItem: false
            currentIndex: 0

            Accessible.role: Accessible.List
            Accessible.name: qsTr("Site records")

            Keys.onPressed: (event) => {
                const row = currentItem as SiteRow
                if (event.key === Qt.Key_Up)
                    goTo(currentIndex - 1, Qt.TabFocusReason)
                else if (event.key === Qt.Key_Down)
                    goTo(currentIndex + 1, Qt.TabFocusReason)
                else if (event.key === Qt.Key_Home)
                    goTo(0, Qt.TabFocusReason)
                else if (event.key === Qt.Key_End)
                    goTo(count - 1, Qt.TabFocusReason)
                else if (event.key === Qt.Key_Delete && row?.focused)
                    view.forgetRequested(row.site)
                else
                    return
                event.accepted = true
            }

            T.ScrollBar.vertical: ThinScrollBar {
                onPressedChanged: list.scrolled = !list.atYBeginning
            }

            header: ColumnLayout {
                x: list.side
                width: list.width - 2 * list.side
                spacing: 0

                LeafHeading {
                    text: qsTr("Site records")
                    // The margin of the leaf, which scrolls with it.
                    Layout.topMargin: Theme.leafMargin
                }
                LeafText {
                    words: view.guest ? qsTr("These are all the sites this guest window remembers.")
                                      : qsTr("These are all the sites %1 remembers.")
                    values: [view.handle]
                }
                LeafText {
                    words: view.guest
                           ? qsTr("They are kept in memory until you close this window, then gone.")
                           : qsTr("Wakaba forgets a site after a week without a visit. Each visit starts the week again.")
                }
                LeafText {
                    visible: list.count === 0 && view.problem === "" && !view.loading
                    words: qsTr("No sites yet.")
                    Layout.topMargin: 30
                }
                LeafNote {
                    visible: list.count > 0 && view.chosenSite === ""
                    words: qsTr("Pick a site to see what is kept about it.")
                }
                LeafText {
                    visible: view.loading
                    words: qsTr("Reading site records...")
                }
                ProblemText {
                    text: view.problem
                    Layout.fillWidth: true
                    Layout.topMargin: 12
                }
                RowLayout {
                    id: titles

                    component Title: UiText {
                        font: Theme.columnTitleFont
                        Layout.preferredWidth: Theme.recordDate
                        Layout.fillWidth: view.narrow
                        Layout.preferredHeight: 41
                    }

                    visible: list.count > 0
                    spacing: 8
                    Layout.topMargin: 24
                    Layout.leftMargin: 10
                    Layout.rightMargin: 10

                    Title {
                        visible: !view.narrow
                        text: qsTr("Site")
                        Layout.fillWidth: true
                    }
                    Title {
                        text: qsTr("Last visit")
                    }
                    Title {
                        visible: !view.guest
                        text: qsTr("Forget date")
                    }
                    Item {
                        Layout.preferredWidth: 42
                    }
                }
                Rectangle {
                    visible: titles.visible
                    color: Theme.line
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                }
            }

            footer: Item {
                width: list.width
                height: list.count > 0 ? 24 + forgetAll.height + Theme.leafMargin : 0
            }
            delegate: SiteRow {
                id: row

                // ListView may retain a removed delegate while moving the focus.
                visible: index >= 0
                width: list.width
                sideMargin: list.side
                glyph: view.glyphOf(site) // qmllint disable use-proper-function
                chosen: site === view.chosenSite && !view.askingAll
                details: view.details
                detailLimit: list.height
                function revealDetail() {
                    list.revealAnswers(row)
                }
                onDetailsReady: Qt.callLater(revealDetail)
                onInDetailsChanged: if (inDetails) {
                    revealDetail()
                    Qt.callLater(revealDetail)
                }
                onHeightChanged: if (inDetails)
                    Qt.callLater(revealDetail)
                onDetailLimitChanged: if (inDetails)
                    Qt.callLater(revealDetail)
                current: ListView.isCurrentItem
                narrow: view.narrow
                decays: !view.guest
                forgetting: view.forgettingAll || view.forgettingSites.includes(site)
                // See ScrollArea.
                onFocusedChanged: if (focused && !mouse.pressed) {
                    list.currentIndex = index
                    list.reveal(index)
                }
                onPicked: {
                    list.goTo(index, Qt.MouseFocusReason)
                    view.siteChosen(site)
                }
                onForgetRequested: {
                    list.goTo(index, Qt.MouseFocusReason)
                    view.forgetRequested(site)
                }
            }
        }
        Loader {
            active: view.askingAll
            visible: active
            sourceComponent: view.question
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min((item as Item)?.implicitHeight ?? 0, view.height)
        }
        // The rest stays empty.
        Item {
            visible: view.askingAll
            Layout.fillHeight: true
        }
    }
    LeafButton {
        id: forgetAll

        parent: list.footerItem
        x: list.side
        y: 24
        visible: list.count > 0 && !view.askingAll
        glyph: "forget"
        text: qsTr("Forget all sites")
        ink: Theme.danger
        onActiveFocusChanged: if (activeFocus) list.positionViewAtEnd()
        onClicked: view.forgetAllRequested()
    }
    // Above the rows, because a button keeps to itself that the mouse is over it.
    Item {
        anchors.fill: parent

        HoverHandler {
            id: pointer

            enabled: !view.askingAll
            onHoveredChanged: aiming.restart()
            onPointChanged: aiming.restart()
        }
    }
    Timer {
        id: aiming

        interval: 3000
    }
    PressWatch {
        id: mouse

        anchors.fill: parent
    }
}
