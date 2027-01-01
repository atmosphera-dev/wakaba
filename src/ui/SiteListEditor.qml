// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import "Fields.js" as Fields

ColumnLayout {
    id: editor

    required property bool allowing
    required property list<string> sites
    required property string removedSite
    required property var preview
    required property var add
    signal removeRequested(string site)
    signal undoRequested()

    readonly property var result: address.text ? preview(address.text, allowing) : null
    readonly property bool ready: !!result?.site && !result.problem
    property int current: 0
    spacing: 0

    function startOver() {
        Fields.replaceText(address, "")
        current = 0
    }
    // Once all has changed that belongs together. Otherwise it could say something about lists
    // that are only empty because the profile was locked.
    function sayPreview() {
        if (ready && previewText.visible)
            previewText.Accessible.announce(previewText.Accessible.name, Accessible.Polite)
    }
    function submit() {
        if (ready && add(address.text, allowing))
            address.clear()
        address.forceActiveFocus(Qt.TabFocusReason)
        if (error.visible)
            error.announce()
    }
    function focusRow(index: int) {
        const row = rows.itemAt(Math.max(0, Math.min(rows.count - 1, index))) as Site
        if (row)
            row.takeFocus()
        else
            address.forceActiveFocus(Qt.TabFocusReason)
    }
    function remove(site: string) {
        removeRequested(site)
        if (removedSite === site)
            undo.forceActiveFocus(Qt.TabFocusReason)
    }
    function restore() {
        const site = removedSite
        undoRequested()
        if (!removedSite)
            focusRow(sites.indexOf(site))
    }

    LeafHeading {
        id: heading

        section: true
        text: editor.allowing ? qsTr("Allowed sites") : qsTr("Blocked sites")
    }
    LeafText {
        id: description

        Layout.topMargin: 6
        words: !editor.allowing ? qsTr("These sites stay closed. %1, not even inside other pages.")
             : editor.sites.length ? qsTr("Only these sites open. Pictures and videos they show from other sites still load.")
             : qsTr("Add one site here and %1 will open. Pictures and videos they show from other sites still load.")
        values: editor.allowing ? [qsTr("only sites on this list")] : [qsTr("Nothing from them loads")]
    }

    // The name beside an action can wrap onto several lines.
    component RowAction: FlatButton {
        required property Item line

        font: Theme.profileFont
        ink: Theme.blue
        revealRectangle: Qt.rect(0, -y, width, line.height)
    }
    component Site: ColumnLayout {
        id: row

        required property int index
        readonly property string site: editor.sites[index] ?? ""
        Layout.fillWidth: true
        spacing: 0

        function takeFocus() {
            removeButton.forceActiveFocus(Qt.TabFocusReason)
        }

        Rectangle {
            visible: row.index > 0
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.current
        }
        RowLayout {
            id: siteLine

            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.topMargin: 4
            Layout.bottomMargin: 4
            spacing: 10

            UiText {
                text: row.site
                color: palette.text
                font: Theme.leafFont
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            RowAction {
                id: removeButton

                line: siteLine
                text: qsTr("Remove")
                label: editor.allowing ? qsTr("Remove %1 from allowed sites").arg(row.site)
                                       : qsTr("Remove %1 from blocked sites").arg(row.site)
                activeFocusOnTab: row.index === editor.current
                onActiveFocusChanged: if (activeFocus) editor.current = row.index
                onClicked: editor.remove(row.site)
                Keys.onUpPressed: editor.focusRow(row.index - 1)
                Keys.onDownPressed: editor.focusRow(row.index + 1)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                        editor.focusRow(event.key === Qt.Key_Home ? 0 : editor.sites.length - 1)
                        event.accepted = true
                    }
                }
            }
        }
    }
    Rectangle {
        visible: editor.sites.length > 0
        Layout.fillWidth: true
        Layout.topMargin: 10
        implicitHeight: entries.implicitHeight + 2
        radius: Theme.controlRadius
        color: Theme.quietButton
        border.color: Theme.quietButtonBorder
        Accessible.role: Accessible.List
        Accessible.name: heading.text
        ColumnLayout {
            id: entries
            anchors { fill: parent; margins: 1 }
            spacing: 0
            Repeater {
                id: rows

                model: editor.sites.length
                onCountChanged: editor.current = Math.max(0, Math.min(editor.current, count - 1))
                Site {}
            }
        }
    }
    Rectangle {
        visible: editor.removedSite !== ""
        Layout.topMargin: 10
        Layout.fillWidth: true
        implicitHeight: removed.implicitHeight + 8
        radius: Theme.controlRadius
        color: Theme.current
        RowLayout {
            id: removed
            anchors { fill: parent; leftMargin: 14; rightMargin: 14 }
            LeafText {
                Layout.topMargin: 0
                words: qsTr("Removed %1")
                values: [editor.removedSite]
            }
            RowAction {
                id: undo
                line: removed
                text: qsTr("Undo")
                label: qsTr("Undo removal of %1").arg(editor.removedSite)
                onClicked: editor.restore()
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 12
        spacing: 14
        TextBox {
            id: address

            readonly property rect revealRectangle: Qt.rect(0, 0, width, height + feedback.height)
            Layout.fillWidth: true
            label: editor.allowing ? qsTr("Site to allow") : qsTr("Site to block")
            Accessible.description: description.Accessible.name + " " + (error.text || previewText.Accessible.name)
            onAccepted: editor.submit()
            UiText {
                anchors { fill: parent; leftMargin: 15; rightMargin: 15 }
                visible: !address.text && !address.preeditText
                text: qsTr("Type or paste an address")
                font: Theme.leafFont
                elide: Text.ElideRight
                color: Theme.noteInk
                Accessible.ignored: true
            }
        }
        LeafButton {
            text: editor.allowing ? qsTr("Allow site") : qsTr("Block site")
            look: editor.ready ? LeafButton.Look.Main : LeafButton.Look.Plain
            revealRectangle: Qt.rect(0, 0, width, height + feedback.height + 2)
            onClicked: editor.submit()
        }
    }
    ColumnLayout {
        id: feedback

        Layout.fillWidth: true
        spacing: 0
        LeafText {
            id: previewText
            visible: editor.ready
            words: !editor.ready ? "" : !editor.allowing ? qsTr("Block %1.")
                 : editor.sites.length ? qsTr("Allow %1.") : qsTr("Only %1 will open.")
            values: [editor.result?.site ?? ""]
            Accessible.onNameChanged: Qt.callLater(editor.sayPreview)
        }
        ProblemText {
            id: error
            text: editor.result?.problem ?? ""
            Layout.topMargin: 8
        }
    }
}
