// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

// What Wakaba is and what it is made of, on a card over the whole window. The licenses
// are on its other side.
T.Popup {
    id: about

    // What is built in, one line each: name and value.
    property var facts: []
    // What Wakaba is made of, with name and license.
    property var licenses: []
    // Gives the text of one of them.
    property var licenseTextOf: (index) => ""

    // Whether the side with the licenses is shown, and which one of them.
    property bool turned: false
    property int chosen: 0

    // Whether the keyboard is used, which then has to be seen.
    property bool byKeyboard: false

    function show(byKeyboard: bool) {
        about.byKeyboard = byKeyboard
        open()
    }
    // The keyboard begins at the button that is wanted most.
    function takeFocus() {
        const button = turned ? back : close
        button.forceActiveFocus(byKeyboard ? Qt.TabFocusReason : Qt.OtherFocusReason)
    }
    function turn(to: bool, byKeyboard: bool) {
        turned = to
        chosen = 0
        about.byKeyboard = byKeyboard
        takeFocus()
    }

    readonly property real side: 24
    readonly property FocusKeeper focusKeeper: FocusKeeper {}

    parent: T.Overlay.overlay
    x: Math.round(((parent?.width ?? 0) - width) / 2)
    y: Math.round(((parent?.height ?? 0) - height) / 2)
    width: Math.min(turned ? 680 : Theme.cardWidth, (parent?.width ?? 0) - 2 * side)
    height: turned ? (parent?.height ?? 0) - 2 * side
                   : front.implicitHeight + topPadding + bottomPadding
    padding: Theme.cardPadding
    modal: true
    focus: true
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside
    T.Overlay.modal: Rectangle {
        color: Theme.veil
    }
    onAboutToShow: {
        turned = false
        focusKeeper.note(parent)
    }
    onOpened: takeFocus()
    onClosed: focusKeeper.giveBack()

    background: CardPlate {}
    contentItem: FocusScope {
        Accessible.role: Accessible.Dialog
        Accessible.name: qsTr("About Wakaba")

        ColumnLayout {
            id: front

            anchors { left: parent.left; right: parent.right }
            visible: !about.turned
            spacing: 0

            Brand {}
            UiText {
                text: qsTr("A privacy focused browser for learning how the web and browsers work")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                Layout.topMargin: 10
                Layout.bottomMargin: 12
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
            Repeater {
                model: about.facts

                RowLayout {
                    id: fact

                    required property var modelData

                    spacing: Theme.controlGap
                    Layout.preferredHeight: 26
                    Accessible.role: Accessible.StaticText
                    Accessible.name: qsTr("%1: %2").arg(modelData.name).arg(modelData.value)

                    UiText {
                        text: fact.modelData.name
                        font: Theme.controlFont
                        Accessible.ignored: true
                        Layout.preferredWidth: 100
                    }
                    UiText {
                        text: fact.modelData.value
                        elide: Text.ElideRight
                        Accessible.ignored: true
                        Layout.fillWidth: true
                    }
                }
            }
            UiText {
                text: qsTr("Copyright 2026 Alex Indigo. Wakaba is free software: you may share and change it under the GNU General Public License, version 3 or later. It comes without any warranty. The logo and the profile icons have their own license: non-commercial use only.")
                font: Theme.leafNoteFont
                color: Theme.noteInk
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                Layout.topMargin: 12
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
            RowLayout {
                spacing: Theme.controlGap
                Layout.topMargin: 16
                Layout.alignment: Qt.AlignRight

                FlatButton {
                    text: qsTr("Licenses")
                    horizontalPadding: 14
                    onClicked: about.turn(true, visualFocus)
                }
                FlatButton {
                    id: close

                    text: qsTr("Close")
                    ink: Theme.onDeep
                    fill: Theme.deepColor(Theme.WindowKind.Profiles)
                    horizontalPadding: 24
                    onClicked: about.close()
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            visible: about.turned
            spacing: 12

            RowLayout {
                spacing: Theme.controlGap

                FlatButton {
                    id: back

                    glyph: "back"
                    label: qsTr("Back")
                    onClicked: about.turn(false, visualFocus)
                }
                UiText {
                    text: qsTr("Licenses")
                    font: Theme.paneFont
                    Layout.fillWidth: true
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                FlatButton {
                    glyph: "close"
                    label: qsTr("Close")
                    onClicked: about.close()
                }
            }
            Flow {
                spacing: 4
                Layout.fillWidth: true
                Accessible.role: Accessible.PageTabList
                Accessible.name: qsTr("What Wakaba is made of")

                Repeater {
                    model: about.licenses

                    FlatButton {
                        required property int index
                        required property var modelData
                        readonly property bool current: index === about.chosen

                        text: modelData.name
                        horizontalPadding: 12
                        fill: current ? Theme.current : "transparent"
                        Accessible.role: Accessible.PageTab
                        Accessible.selected: current
                        Accessible.onPressAction: click()
                        onClicked: about.chosen = index
                    }
                }
            }
            UiText {
                text: about.licenses[about.chosen]?.license ?? ""
                font: Theme.noticeFont
                Layout.fillWidth: true
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Flickable {
                    id: scroller

                    function scroll(distance: real) {
                        contentY = Math.max(0, Math.min(contentHeight - height, contentY + distance))
                    }

                    contentWidth: width
                    contentHeight: words.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    pixelAligned: true
                    activeFocusOnTab: true
                    anchors.fill: parent
                    T.ScrollBar.vertical: ThinScrollBar {}
                    Accessible.role: Accessible.StaticText
                    Accessible.name: words.text
                    Keys.onPressed: (event) => {
                        const page = height - 40
                        const distance = ({ [Qt.Key_Up]: -40, [Qt.Key_Down]: 40,
                                            [Qt.Key_PageUp]: -page, [Qt.Key_PageDown]: page,
                                            [Qt.Key_Space]: page, [Qt.Key_Home]: -contentHeight,
                                            [Qt.Key_End]: contentHeight })[event.key]
                        event.accepted = distance !== undefined
                        if (event.accepted)
                            scroll(distance)
                    }

                    Scrolling {
                        target: scroller
                    }
                    UiText {
                        id: words

                        width: scroller.width - 12
                        text: about.turned ? about.licenseTextOf(about.chosen) : "" // qmllint disable use-proper-function
                        font: Theme.mono(13, 520)
                        color: Theme.sourceInk
                        verticalAlignment: Text.AlignTop
                        wrapMode: Text.Wrap
                        onTextChanged: scroller.contentY = 0
                    }
                }
                FocusRing {
                    visible: scroller.activeFocus
                }
            }
        }
    }
}
