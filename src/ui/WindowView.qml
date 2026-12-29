// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry

// Everything in a browser window. It shows what it is given and reports what the
// kid wants; it does nothing about it by itself.
FocusScope {
    id: view

    // One of Theme.WindowKind.
    required property int kind

    // Password profiles, only used in a profiles window; see ProfileColumn.
    property alias profiles: profileColumn.profiles
    property alias selectedProfile: profileColumn.selected
    property alias canLockAll: profileColumn.canLockAll

    // Whether the selected profile is locked. Then its page to unlock it is shown
    // in place of everything else beside the column; see LockPage.
    property bool profileLocked: false
    property alias profilePicture: lockPage.picture
    property alias lockReason: lockPage.reason
    property alias unlockAttempt: lockPage.attempt
    property alias lockProgress: lockPage.lockProgress
    property alias changesLost: lockPage.changesLost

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
    property alias loading: addressRow.loading
    property alias addressEditable: addressRow.addressEditable

    // The page goes here; see Book.
    default property alias page: pageSlot.data
    property alias hasPage: book.hasPage
    property alias darkPage: book.darkPage
    // Whether it is one of Wakaba's own pages and not a site's.
    property alias ownPage: book.ownPage
    property alias pointedBox: book.pointedBox
    property alias pointedHidden: book.pointedHidden
    property alias pointedNode: book.pointedNode
    property alias sourceModel: book.sourceModel
    property alias stylesModel: book.stylesModel
    readonly property alias mixing: book.mixing
    property alias bookRatio: book.ratio
    property alias canCloseSource: book.canCloseSource
    readonly property alias held: book.held
    // The first heading as code, shown while the source is folded; see FoldedSource.
    property string glimpse
    // Whether the kid closed the source. It belongs to the window, whatever page or
    // profile is shown.
    property bool sourceClosed: false

    // The site records or the settings, shown in place of the address and the book: which
    // of them, the item for it, and where the way back leads. Of a locked profile only
    // the settings can be shown.
    property int place: PlaceButtons.Place.None
    property alias placeItem: placeSlot.data
    property alias backLabel: placeRow.backLabel

    // Something that takes the whole window while covered is true, for example SetupView.
    property alias cover: coverSlot.data
    property bool covered: false

    // What the menu offers, besides what is always possible. Tabs and settings are in it
    // where they are in the window, too.
    property bool canOpenGuestWindow: true
    property bool canOpenNoProfileWindow: true
    property bool hasRecords: kind !== Theme.WindowKind.NoProfile
    property bool hasSettings: kind !== Theme.WindowKind.NoProfile

    // Whether the line that explains the kind of window is shown.
    property bool explained: false
    // Strips above the book, for example DownloadStrip, one under the other. They
    // take the width of their parent.
    property alias strips: stripSlot.data
    // Whether the site tried to open another page.
    property bool popupBlocked: false
    // Whether the kid wants to be told about that.
    property bool popupNotice: true

    signal profileChosen(string handle)
    signal unlockRequested(PasswordHandover password)
    signal addProfileRequested()
    signal lockAllRequested()
    signal guestWindowRequested()
    signal noProfileWindowRequested()
    signal profilesWindowRequested()
    signal tabChosen(int tabId)
    signal tabCloseRequested(int tabId)
    // The tab was dragged to this place among the others.
    signal tabMoved(int tabId, int row)
    signal newTabRequested()
    signal explanationToggled()
    signal backRequested()
    signal forwardRequested()
    signal reloadRequested()
    signal stopRequested()
    signal addressEntered(string text)
    signal addressLeft()
    signal lockRequested()
    signal recordsRequested()
    signal settingsRequested()
    signal aboutRequested(bool byKeyboard)
    signal quitRequested()
    // Back from the site records or the settings.
    signal placeLeft()
    signal popupOpenRequested()
    signal popupDismissed()
    signal pointed(int nodeId)
    signal sourceChosen(int nodeId)
    signal sourceTouched()

    function focusAddress(reason: int) {
        addressRow.focusAddress(reason)
    }
    // See AddressField.
    function addressDraft(): var {
        return addressRow.addressDraft()
    }
    function putAddressDraft(draft: var) {
        addressRow.putAddressDraft(draft)
    }
    function showAddress() {
        addressRow.showAddress()
    }
    // See SourceView.
    function sourcePlace(): var {
        return book.sourcePlace()
    }
    function goToSourcePlace(place: var) {
        book.goToSourcePlace(place)
    }
    function focusMode(reason: int) {
        modeButton.forceActiveFocus(reason)
    }
    // Opens the menu for the keyboard, or closes it.
    function toggleMenu() {
        if (!covered) {
            const anchor = locked && !placeShown ? lockBar.menuButton : menuButton
            revealControl(anchor)
            appMenu.toggle(anchor, true)
        }
    }
    function revealControl(control: Item) {
        const place = Geometry.focusRectangle(control, rightContent)
        rightArea.show(place.y, place.height)
    }
    function revealFocus() {
        if (!focused || !Geometry.isInside(focused, rightContent))
            return
        const place = Geometry.focusRectangle(focused, rightContent)
        rightArea.showFocused(place.y, place.height)
    }
    readonly property Item focused: Window.activeFocusItem
    onFocusedChanged: Qt.callLater(revealFocus)
    onHeightChanged: Qt.callLater(revealFocus)

    Connections {
        target: view.focused
        ignoreUnknownSignals: true
        function onRevealRectangleChanged() { Qt.callLater(view.revealFocus) }
    }
    function closeMenu() {
        appMenu.close()
    }
    function closeSource(reason: int) {
        if (narrow)
            turned = false
        else
            sourceClosed = true
        book.focusSourceButton(reason)
    }
    function openSource(reason: int) {
        showSource()
        book.focusSourceButton(reason)
    }
    // These change only what is seen, and leave the keyboard where it is.
    function showSource() {
        sourceClosed = false
        turned = narrow
    }
    function showPage() {
        turned = false
    }
    function revealMatch() {
        book.revealMatch()
    }
    // Also opens the source if it isn't there.
    function showMatch() {
        showSource()
        book.showMatch()
    }
    function movePointer(scenePosition: point) {
        book.movePointer(scenePosition)
    }
    function resetPointer() {
        book.resetPointer()
    }
    function forgetMovement() {
        book.forgetMovement()
    }
    function followSource(nodeId: int, part: real) {
        book.followSource(nodeId, part)
    }

    readonly property bool slim: width < Theme.slimWindow
    readonly property bool narrow: width < Theme.narrowWindow
    // Whether a narrow window shows the source in place of the page.
    property bool turned: false
    readonly property var sides: Geometry.bookSides(narrow, sourceClosed, turned)
    readonly property bool withProfiles: kind === Theme.WindowKind.Profiles
    readonly property bool locked: withProfiles && profileLocked
    readonly property bool placeShown: place === PlaceButtons.Place.Settings
                                       || place === PlaceButtons.Place.Records && !locked
    readonly property color deep: Theme.deepColor(kind)
    readonly property string modeName: withProfiles
                                       ? (narrow ? qsTr("%1: encrypted")
                                                 : qsTr("%1: encrypted on disk")).arg(selectedProfile)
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

    // A window that gets narrow again starts with the page.
    onNarrowChanged: turned = false

    AppMenu {
        id: appMenu

        canOpenTab: view.canAddTabs && !view.locked
        canOpenGuestWindow: view.canOpenGuestWindow
        canOpenNoProfileWindow: view.canOpenNoProfileWindow
        canOpenProfilesWindow: !view.withProfiles
        hasSource: view.canCloseSource && !view.locked && !view.placeShown
        sourceShown: view.sides.source
        hasSettings: view.hasSettings
        onNewTabRequested: view.newTabRequested()
        onGuestWindowRequested: view.guestWindowRequested()
        onNoProfileWindowRequested: view.noProfileWindowRequested()
        onProfilesWindowRequested: view.profilesWindowRequested()
        onSourceToggled: {
            const reason = byKeyboard ? Qt.TabFocusReason : Qt.OtherFocusReason
            if (sourceShown)
                view.closeSource(reason)
            else
                view.openSource(reason)
        }
        onSettingsRequested: view.settingsRequested()
        onAboutRequested: view.aboutRequested(byKeyboard)
        onQuitRequested: view.quitRequested()
    }

    Item {
        id: coverSlot

        anchors.fill: parent
        visible: view.covered
    }
    RowLayout {
        anchors.fill: parent
        visible: !view.covered
        spacing: 0

        ProfileColumn {
            id: profileColumn

            slim: view.slim
            visible: view.withProfiles
            Layout.fillHeight: true
            Layout.preferredWidth: implicitWidth
            onProfileChosen: (handle) => view.profileChosen(handle)
            onAddRequested: view.addProfileRequested()
            onLockAllRequested: view.lockAllRequested()
            onGuestWindowRequested: view.guestWindowRequested()
            onNoProfileWindowRequested: view.noProfileWindowRequested()
        }

        ScrollArea {
            id: rightArea

            Layout.fillWidth: true
            Layout.fillHeight: true
            vertical: true
            contentLength: Math.max(height, view.locked && !view.placeShown
                                    ? lockedContent.Layout.minimumHeight
                                    : browsingContent.Layout.minimumHeight)

            Item {
                id: rightContent

                width: rightArea.width
                height: rightArea.contentLength

                ColumnLayout {
                    id: lockedContent

                    anchors.fill: parent
                    visible: view.locked && !view.placeShown
                    spacing: 0

                    LockBar {
                        id: lockBar

                        menu: appMenu
                        handle: view.selectedProfile
                        reason: lockPage.done ? view.lockReason : ""
                        done: lockPage.done
                        showSettings: view.hasSettings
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
                        onLockRequested: view.lockRequested()
                    }
                }

                ColumnLayout {
                    id: browsingContent

                    anchors.fill: parent
                    visible: !view.locked || view.placeShown
                    spacing: 0

                    Rectangle {
                        id: rail

                        visible: !view.locked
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
                                leftMargin: view.narrow ? 8 : 14
                                // Like the row below, whose last button is under the menu's.
                                rightMargin: 14
                                topMargin: 6
                                bottomMargin: 7
                            }
                            spacing: view.narrow ? 0 : 5

                            Brand {
                                slim: view.narrow
                                visible: !view.withProfiles
                                Layout.rightMargin: 10
                            }
                            TabStrip {
                                id: tabStrip

                                compact: view.narrow
                                Layout.fillWidth: true
                                onTabChosen: (tabId) => view.tabChosen(tabId)
                                onTabCloseRequested: (tabId) => view.tabCloseRequested(tabId)
                                onTabMoved: (tabId, row) => view.tabMoved(tabId, row)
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
                                horizontalPadding: view.narrow ? 7 : 13
                                Layout.leftMargin: view.narrow ? 0 : 6
                                onClicked: view.explanationToggled()
                            }
                            MenuButton {
                                id: menuButton

                                menu: appMenu
                            }
                        }
                    }

                    AddressRow {
                        id: addressRow

                        visible: !view.placeShown
                        compact: view.narrow
                        showLock: view.withProfiles
                        showRecords: view.hasRecords
                        showSettings: view.hasSettings
                        Layout.fillWidth: true
                        onBackRequested: view.backRequested()
                        onForwardRequested: view.forwardRequested()
                        onReloadRequested: view.reloadRequested()
                        onStopRequested: view.stopRequested()
                        onAddressEntered: (text) => view.addressEntered(text)
                        onAddressLeft: view.addressLeft()
                        onLockRequested: view.lockRequested()
                        onRecordsRequested: view.recordsRequested()
                        onSettingsRequested: view.settingsRequested()
                    }

                    PlaceRow {
                        id: placeRow

                        visible: view.placeShown
                        backLabel: qsTr("Back")
                        place: view.place
                        compact: view.narrow
                        showLock: view.withProfiles && !view.locked
                        showRecords: view.hasRecords && !view.locked
                        showSettings: view.hasSettings
                        Layout.fillWidth: true
                        onBackRequested: view.placeLeft()
                        onLockRequested: view.lockRequested()
                        onRecordsRequested: view.recordsRequested()
                        onSettingsRequested: view.settingsRequested()
                    }

                    InfoBar {
                        visible: view.explained && !view.locked
                        text: view.explanation
                        Layout.fillWidth: true
                    }

                    PopupNotice {
                        visible: view.popupBlocked && view.popupNotice && !view.placeShown
                        actionFill: view.deep
                        Layout.fillWidth: true
                        onOpenRequested: view.popupOpenRequested()
                        onDismissed: view.popupDismissed()
                    }

                    // Not a layout, which keeps its height when the last strip is hidden. It
                    // can say what a profile does, so it isn't shown while that is locked.
                    Column {
                        id: stripSlot

                        visible: !view.locked
                        Layout.fillWidth: true
                    }

                    Item {
                        id: placeSlot

                        visible: view.placeShown
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: Theme.paneLabel + Theme.control + 2 * Theme.panePadding
                    }

                    Book {
                        id: book

                        visible: !view.placeShown
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: Theme.paneLabel + Theme.control + 2 * Theme.cardMargin
                        onPointed: (nodeId) => view.pointed(nodeId)
                        onSourceChosen: (nodeId) => view.sourceChosen(nodeId)
                        onSourceTouched: view.sourceTouched()
                        showPage: view.sides.page
                        showSource: view.sides.source
                        glimpse: view.narrow ? "" : view.glimpse
                        onCloseSourceRequested: (reason) => view.closeSource(reason)
                        onOpenSourceRequested: (reason) => view.openSource(reason)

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
                                 : view.withProfiles ? qsTr("%1 is unlocked").arg(view.selectedProfile)
                                                     : qsTr("No-profile window")
                            picture: view.withProfiles ? view.profilePicture : ""
                            text: view.withProfiles
                                  ? qsTr("Wakaba remembers sites in this profile because you unlocked it.")
                                  : view.explanation
                            moreText: view.withProfiles ? qsTr("%1.").arg(view.explanation) : ""
                            hint: view.kind === Theme.WindowKind.Guest
                                  ? qsTr("Each guest window starts fresh.")
                                  : view.withProfiles && view.hasRecords
                                    ? qsTr("To forget a site sooner, open Site records.") : ""
                        }
                    }
                }
            }
        }
    }
}
