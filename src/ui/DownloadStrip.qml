// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import "Numbers.js" as Numbers
import "Geometry.js" as Geometry

// Asks where to save a download, then shows how far it is and where it went. What
// happens with the file is up to whoever places it.
Rectangle {
    id: strip

    enum Phase {
        Asking,
        Saving,
        Saved,
        Failed
    }

    property int phase: DownloadStrip.Phase.Asking
    // The name the site suggests.
    property string fileName
    // Folders as shown, for example ~/Downloads, and which one is chosen.
    property var folders: []
    property alias folder: choice.folder
    // In bytes; negative when the site doesn't say.
    property real size: -1
    // From 0 to 1; negative when it can't be known.
    property real progress: -1
    // Where it is saved, for example ~/Downloads/volcano.pdf.
    property string path
    // Why it failed, in a sentence.
    property string problem
    // Whether the page asks although the kid keeps saying no.
    property bool canStop: false
    property color actionFill: Theme.deepColor(Theme.WindowKind.Profiles)

    signal saveRequested(string fileName, int folder)
    signal otherFolderRequested()
    signal cancelRequested()
    // No to this download and to all later ones of the page.
    signal stopRequested()
    signal dismissed()

    readonly property bool asking: phase === DownloadStrip.Phase.Asking
    readonly property bool saving: phase === DownloadStrip.Phase.Saving
    readonly property bool ended: !asking && !saving

    // A download without a name can't be saved; the kid is brought to the name then.
    function save() {
        const name = nameField.text.trim()
        if (name === "")
            nameField.forceActiveFocus(Qt.OtherFocusReason)
        else
            saveRequested(name, folder)
    }
    readonly property Item focused: Window.activeFocusItem
    function revealFocus() {
        if (focused && Geometry.isInside(focused, prefix)) {
            const place = focused.mapToItem(prefix, 0, 0, focused.width, focused.height)
            prefixArea.showFocused(place.x, place.width)
        }
    }
    onFocusedChanged: Qt.callLater(revealFocus)
    onWidthChanged: Qt.callLater(revealFocus)

    implicitHeight: 57 + (again.visible ? again.height : 0)
    color: Theme.notice
    onPhaseChanged: if (ended)
        strip.Accessible.announce(ending.text + " " + place.text)

    component Words: UiText {
        font: Theme.noticeFont
        Layout.minimumWidth: implicitWidth
    }

    RowLayout {
        anchors { left: parent.left; right: parent.right; leftMargin: 18; rightMargin: 18 }
        height: 56
        spacing: 12

        ScrollArea {
            id: prefixArea

            Layout.fillWidth: true
            Layout.fillHeight: true
            contentLength: Math.max(width, prefix.Layout.minimumWidth)

            RowLayout {
                id: prefix

                width: prefixArea.contentLength
                height: prefixArea.height
                spacing: 12

                Icon {
                    name: strip.phase === DownloadStrip.Phase.Saved ? "check"
                        : strip.phase === DownloadStrip.Phase.Failed ? "close" : "download"
                }

                Words {
                    visible: strip.asking
                    text: qsTr("Save as")
                    Accessible.ignored: true
                }
                T.TextField {
                    id: nameField

                    visible: strip.asking
                    implicitHeight: Theme.addressHeight
                    leftPadding: 13
                    rightPadding: 13
                    font: Theme.fieldFont
                    color: Theme.ink
                    selectionColor: strip.actionFill
                    selectedTextColor: Theme.onDeep
                    verticalAlignment: TextInput.AlignVCenter
                    renderType: TextInput.NativeRendering
                    activeFocusOnTab: true
                    text: strip.fileName
                    z: activeFocus ? 1 : 0
                    Layout.fillWidth: true
                    Layout.minimumWidth: 90
                    Layout.preferredWidth: 300
                    Layout.maximumWidth: 300
                    Accessible.name: qsTr("File name")
                    onAccepted: strip.save()

                    Connections {
                        target: strip

                        function onFileNameChanged() {
                            nameField.text = strip.fileName
                        }
                    }

                    background: Rectangle {
                        radius: Theme.controlRadius
                        color: Theme.field
                        border.width: 1
                        border.color: Theme.fieldBorder

                        FocusRing {
                            visible: nameField.activeFocus
                        }
                    }
                }
                Words {
                    visible: strip.asking
                    text: qsTr("In")
                    Accessible.ignored: true
                }
                FolderChoice {
                    id: choice

                    visible: strip.asking
                    folders: strip.folders
                    Layout.fillWidth: true
                    Layout.minimumWidth: 100
                    Layout.preferredWidth: 235
                    Layout.maximumWidth: 235
                    onOtherRequested: strip.otherFolderRequested()
                }
                Words {
                    visible: strip.asking && strip.size >= 0
                    text: Numbers.sizeText(strip.size)
                }
                Item {
                    visible: strip.asking
                    Layout.fillWidth: true
                }
                Words {
                    id: ending

                    visible: !strip.asking
                    text: strip.saving ? qsTr("Saving")
                        : strip.phase === DownloadStrip.Phase.Saved ? qsTr("Saved to") : qsTr("Not saved")
                }
                UiText {
                    id: place

                    visible: !strip.asking
                    text: strip.phase === DownloadStrip.Phase.Failed ? strip.problem : strip.path
                    font: Theme.noticeFont
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                    Layout.minimumWidth: 60
                    Layout.maximumWidth: strip.saving ? Math.min(Math.ceil(implicitWidth), strip.width / 2) : -1
                }
                Rectangle {
                    id: bar

                    readonly property real value: Math.max(0, Math.min(1, strip.progress))
                    readonly property real minimumValue: 0
                    readonly property real maximumValue: 1

                    visible: strip.saving
                    radius: height / 2
                    color: Theme.progressTrack
                    border.width: 1
                    border.color: Theme.progressBorder
                    Layout.fillWidth: true
                    Layout.preferredHeight: 8
                    Accessible.role: Accessible.ProgressBar
                    Accessible.name: qsTr("Saving")

                    Rectangle {
                        width: Math.round(parent.width * bar.value)
                        height: parent.height
                        radius: Math.min(width, height) / 2
                        // Straight where the rest begins, round once it gets to the end.
                        topRightRadius: Math.max(0, radius - (parent.width - width))
                        bottomRightRadius: topRightRadius
                        color: strip.actionFill
                    }
                }
                Words {
                    visible: strip.saving
                    text: strip.progress < 0 ? qsTr("Size not known")
                                             : qsTr("%1%").arg(Math.floor(bar.value * 100))
                    Layout.minimumWidth: Math.max(implicitWidth, 24)
                }
            }
        }

        FlatButton {
            visible: strip.asking
            glyph: "disk"
            text: qsTr("Save")
            ink: Theme.onDeep
            fill: strip.actionFill
            horizontalPadding: 24
            onClicked: strip.save()
        }
        FlatButton {
            visible: !strip.ended
            text: qsTr("Cancel")
            onClicked: strip.cancelRequested()
        }
        FlatButton {
            visible: strip.ended
            glyph: "close"
            label: qsTr("Dismiss")
            onClicked: strip.dismissed()
        }
    }
    RowLayout {
        id: again

        anchors { left: parent.left; right: parent.right; leftMargin: 18; rightMargin: 18; top: parent.top; topMargin: 50 }
        visible: strip.asking && strip.canStop
        height: 46
        spacing: 12

        UiText {
            text: qsTr("This page keeps asking.")
            font: Theme.controlFont
            elide: Text.ElideRight
            Layout.fillWidth: true
            Layout.leftMargin: Theme.icon + 12
        }
        FlatButton {
            text: qsTr("Stop asking for this page")
            onClicked: strip.stopRequested()
        }
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.line
    }
}
