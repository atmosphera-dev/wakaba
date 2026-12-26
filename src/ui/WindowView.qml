// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

// Everything in a browser window. It shows what it is given and reports what the
// kid wants; it does nothing about it by itself.
FocusScope {
    id: view

    // One of Theme.WindowKind.
    required property int kind

    // Password profiles, only used in a profiles window; see ProfileColumn.
    property alias profiles: profileColumn.profiles
    property alias selectedProfile: profileColumn.selected

    // Whether the selected profile is locked. Then its page to unlock it is shown
    // in place of everything else beside the column; see LockPage.
    property bool profileLocked: false
    property alias profilePicture: lockPage.picture
    property alias lockReason: lockPage.reason
    property alias unlockAttempt: lockPage.attempt

    // See TabStrip.
    property alias tabs: tabStrip.tabs
    property alias activeTab: tabStrip.activeTab
    property alias tabGlyphOf: tabStrip.glyphOf
    property alias canAddTabs: tabStrip.canAdd
    property alias canCloseTabs: tabStrip.canClose

    property alias address: addressRow.address
    property alias canGoBack: addressRow.canGoBack
    property alias canGoForward: addressRow.canGoForward
    property alias canReload: addressRow.canReload
    property alias addressEditable: addressRow.addressEditable

    // The page goes here; see Book.
    default property alias page: pageSlot.data
    property alias hasPage: book.hasPage
    property alias darkPage: book.darkPage
    property alias pointedBox: book.pointedBox
    property alias pointedNode: book.pointedNode
    property alias sourceModel: book.sourceModel
    property alias stylesModel: book.stylesModel
    property alias bookRatio: book.ratio
    property alias canCloseSource: book.canCloseSource
    readonly property alias held: book.held

    // Whether the line that explains the kind of window is shown.
    property bool explained: false
    // Whether the site tried to open another page.
    property bool popupBlocked: false

    signal profileChosen(string handle)
    signal unlockRequested(string password)
    signal addProfileRequested()
    signal lockAllRequested()
    signal guestWindowRequested()
    signal noProfileWindowRequested()
    signal tabChosen(int tabId)
    signal tabCloseRequested(int tabId)
    signal newTabRequested()
    signal explanationToggled()
    signal backRequested()
    signal forwardRequested()
    signal reloadRequested()
    signal addressEntered(string text)
    signal lockRequested()
    signal recordsRequested()
    signal settingsRequested()
    signal popupOpenRequested()
    signal popupDismissed()
    signal pointed(int nodeId)
    signal sourceChosen(int nodeId)
    signal sourceTouched()
    signal closeSourceRequested()

    function focusAddress(reason: int) {
        addressRow.focusAddress(reason)
    }
    function focusMode(reason: int) {
        modeButton.forceActiveFocus(reason)
    }
    function revealMatch() {
        book.revealMatch()
    }
    function showMatch() {
        book.showMatch()
    }
    function movePointer(scenePosition: point) {
        book.movePointer(scenePosition)
    }
    function followSource(nodeId: int, part: real) {
        book.followSource(nodeId, part)
    }

    readonly property bool withProfiles: kind === Theme.WindowKind.Profiles
    readonly property bool locked: withProfiles && profileLocked
    readonly property color deep: Theme.deepColor(kind)
    readonly property string modeName: withProfiles
                                       ? qsTr("%1: encrypted on disk").arg(selectedProfile)
                                       : kind === Theme.WindowKind.Guest ? qsTr("Guest")
                                                                         : qsTr("No profile")
    readonly property string modeGlyph: withProfiles
                                        ? "disk"
                                        : kind === Theme.WindowKind.Guest ? "guest" : "noProfile"
    readonly property string explanation: {
        switch (kind) {
        case Theme.WindowKind.Profiles:
            return qsTr("Kept on disk, encrypted, for this profile. Each site is forgotten a week after its last visit")
        case Theme.WindowKind.Guest:
            return qsTr("Kept in memory until you close this window, then gone")
        default:
            return qsTr("Nothing about the sites you visit is kept, not even until you close the tab")
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        ProfileColumn {
            id: profileColumn

            visible: view.withProfiles
            Layout.fillHeight: true
            Layout.preferredWidth: implicitWidth
            onProfileChosen: (handle) => view.profileChosen(handle)
            onAddRequested: view.addProfileRequested()
            onLockAllRequested: view.lockAllRequested()
            onGuestWindowRequested: view.guestWindowRequested()
            onNoProfileWindowRequested: view.noProfileWindowRequested()
        }

        ColumnLayout {
            visible: view.locked
            spacing: 0

            LockBar {
                handle: view.selectedProfile
                reason: view.lockReason
                fill: view.deep
                Layout.fillWidth: true
                onSettingsRequested: view.settingsRequested()
            }
            LockPage {
                id: lockPage

                handle: view.selectedProfile
                actionFill: view.deep
                Layout.fillWidth: true
                Layout.fillHeight: true
                onUnlockRequested: (password) => view.unlockRequested(password)
            }
        }

        ColumnLayout {
            visible: !view.locked
            spacing: 0

            Rectangle {
                id: rail

                color: Theme.baseColor(view.kind)
                Layout.fillWidth: true
                Layout.preferredHeight: railContent.implicitHeight + 13
                z: 1

                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 1
                    color: Theme.line
                }
                RowLayout {
                    id: railContent

                    anchors {
                        fill: parent
                        leftMargin: 14
                        rightMargin: 20
                        topMargin: 6
                        bottomMargin: 7
                    }
                    spacing: 5

                    Brand {
                        visible: !view.withProfiles
                        Layout.rightMargin: 10
                    }
                    TabStrip {
                        id: tabStrip

                        Layout.fillWidth: true
                        onTabChosen: (tabId) => view.tabChosen(tabId)
                        onTabCloseRequested: (tabId) => view.tabCloseRequested(tabId)
                        onNewTabRequested: view.newTabRequested()
                    }
                    FlatButton {
                        id: modeButton

                        glyph: view.modeGlyph
                        text: view.modeName
                        trailingGlyph: view.explained ? "up" : "down"
                        tip: view.explained ? "" : view.explanation
                        ink: Theme.onDeep
                        fill: view.deep
                        horizontalPadding: 13
                        Layout.leftMargin: 6
                        onClicked: view.explanationToggled()
                    }
                }
            }

            AddressRow {
                id: addressRow

                showLock: view.withProfiles
                showRecords: view.kind !== Theme.WindowKind.NoProfile
                showSettings: view.kind !== Theme.WindowKind.NoProfile
                Layout.fillWidth: true
                onBackRequested: view.backRequested()
                onForwardRequested: view.forwardRequested()
                onReloadRequested: view.reloadRequested()
                onAddressEntered: (text) => view.addressEntered(text)
                onLockRequested: view.lockRequested()
                onRecordsRequested: view.recordsRequested()
                onSettingsRequested: view.settingsRequested()
            }

            InfoBar {
                visible: view.explained
                text: view.explanation
                Layout.fillWidth: true
            }

            PopupNotice {
                visible: view.popupBlocked
                actionFill: view.deep
                Layout.fillWidth: true
                onOpenRequested: view.popupOpenRequested()
                onDismissed: view.popupDismissed()
            }

            Book {
                id: book

                Layout.fillWidth: true
                Layout.fillHeight: true
                onPointed: (nodeId) => view.pointed(nodeId)
                onSourceChosen: (nodeId) => view.sourceChosen(nodeId)
                onSourceTouched: view.sourceTouched()
                onCloseSourceRequested: view.closeSourceRequested()

                Item {
                    id: pageSlot

                    anchors.fill: parent
                    visible: view.hasPage
                }
                EmptyPane {
                    anchors.fill: parent
                    visible: !view.hasPage
                    color: Theme.emptyPage
                    title: view.kind === Theme.WindowKind.Guest ? qsTr("Guest window")
                         : view.withProfiles ? view.selectedProfile : qsTr("No-profile window")
                    text: view.explanation
                    hint: view.kind === Theme.WindowKind.Guest
                          ? qsTr("Each guest window starts fresh.") : ""
                }
            }
        }
    }
}
