// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Geometry.js" as Geometry
import "Words.js" as Words

// Everything in a browser window. It shows what it is given and reports what the
// kid wants; it does nothing about it by itself.
FocusScope {
    id: view

    // What is selected in the bar, one of Theme.WindowKind.
    required property int kind

    // The password profiles, and which of them is selected if one is; see ProfileColumn.
    property alias profiles: choices.profiles
    property alias selectedProfile: choices.selectedProfile
    property alias guestIcon: choices.guestIcon
    property alias noProfileIcon: choices.noProfileIcon
    property string profileColor
    property string guestColor
    property string noProfileColor
    property alias alternatePlace: profileColumn.alternatePlace
    // Whether there is a profile that isn't locked.
    property bool canLockAll: withProfiles
    property var profileEntries: choices.list

    ProfileEntries {
        id: choices

        kind: view.covered ? -1 : view.kind
    }

    // Whether the selected profile is locked. Then its page to unlock it is shown
    // in place of everything else beside the column; see LockPage.
    property bool profileLocked: false
    property alias profilePicture: lockPage.picture
    property alias profileId: lockPage.profileId
    property alias halfDeleted: lockPage.halfDeleted
    property alias downloadName: lockPage.downloadName
    property alias managementBusy: lockPage.managementBusy
    property alias managementProblem: lockPage.managementProblem
    readonly property bool managing: lockPage.managing
    signal deleteRequested(string profileId, string handle)
    signal managementCanceled()
    property alias lockReason: lockPage.reason
    property alias unlockAttempt: lockPage.attempt
    property alias passwordResult: lockPage.passwordResult
    property alias lockProgress: lockPage.lockProgress
    property alias changesLost: lockPage.changesLost

    // See TabStrip.
    property alias tabs: top.tabs
    property alias activeTab: top.activeTab
    property alias tabGlyphOf: top.tabGlyphOf
    property alias canAddTabs: top.canAddTabs
    property alias canCloseTabs: top.canCloseTabs

    property alias address: addressRow.address
    property bool canSizePage: false
    property int pageSizePercent: 100
    readonly property bool sizing: canSizePage && hasPage && !pageOnly && !locked && !covered && !placeShown
    signal pageSizeRequested(int step)
    onPageSizePercentChanged: if (sizing)
        Accessible.announce(qsTr("Page size %1%").arg(pageSizePercent), Accessible.Polite)
    property alias canGoBack: addressRow.canGoBack
    property alias canGoForward: addressRow.canGoForward
    property alias canReload: addressRow.canReload
    property alias loading: addressRow.loading
    property alias addressEditable: addressRow.addressEditable

    // The page goes here; see Book.
    default property alias page: pageSlot.data
    property alias hasPage: book.hasPage
    property bool pageFullScreen: false
    property string fullScreenSite
    property int fullScreenNoticeId: 0
    readonly property bool pageOnly: pageFullScreen && hasPage && !locked && !covered && !placeShown
    onPageOnlyChanged: if (pageOnly) {
        closeMenu()
        resetPointer()
    }
    property bool findOpen: false
    property string findText
    property int findCount: -1
    property int findIndex: 0
    signal findRequested()
    signal findEdited(string text)
    signal findStepRequested(bool forward)
    signal findCloseRequested()

    function focusFind(reason: int) {
        if (findOpen)
            findBar.takeFocus(reason)
    }
    property alias darkPage: book.darkPage
    // Whether it is one of Wakaba's own pages and not a site's.
    property alias ownPage: book.ownPage
    property alias pointedBox: book.pointedBox
    property alias pointedHidden: book.pointedHidden
    property alias pointedNode: book.pointedNode
    property alias sourceModel: book.sourceModel
    property alias stylesModel: book.stylesModel
    readonly property alias changing: book.changing
    property alias bookRatio: book.ratio
    readonly property alias held: book.held
    // The first heading as code, shown while the source is folded; see FoldedSource.
    property string glimpse
    // Whether the kid closed the source. Whoever has the pages keeps it for each profile.
    property bool sourceClosed: false
    property bool connectorLines: true

    // The site records or the settings, shown in place of the address and the book: which
    // of them, the item for it, and where the way back leads. Of a locked profile only
    // the settings can be shown.
    property int place: PlaceButtons.Place.None
    property alias placeItem: placeSlot.data
    property alias backLabel: placeRow.backLabel

    // A page that replaces the browser below the common row, such as SetupView.
    property alias cover: coverSlot.data
    property bool covered: false

    // What the menu offers, besides what is always possible. Tabs and settings are in it
    // where they are in the window, too.
    property bool hasRecords: kind !== Theme.WindowKind.NoProfile
    property bool hasSettings: true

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
    signal guestChosen()
    signal noProfileChosen()
    signal newWindowRequested()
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
    signal profileCloseRequested()
    signal recordsRequested()
    signal settingsRequested()
    signal connectorLinesRequested(bool shown)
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
        top.focusMode(reason)
    }
    // Opens the menu for the keyboard, or closes it.
    function toggleMenu() {
        if (!pageOnly)
            top.toggleMenu()
    }
    function closeMenu() {
        appMenu.close()
    }
    function closeSource(reason: int) {
        if (oneSide)
            turned = false
        else
            sourceClosed = true
        book.focusSource(reason)
    }
    function openSource(reason: int) {
        showSource()
        book.focusSource(reason)
    }
    // These change only what is seen, and leave the keyboard where it is.
    function showSource() {
        sourceClosed = false
        turned = oneSide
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

    readonly property bool narrow: width < Theme.narrowWindow
    // Whether there is only room for one side of the book. Before it has a width nobody knows.
    readonly property bool oneSide: rightArea.width > 0 && rightArea.width < Theme.bothSidesFrom
    // Whether that is the source.
    property bool turned: false
    readonly property var sides: pageOnly ? { page: true, source: false }
                                          : Geometry.bookSides(oneSide, sourceClosed, turned)
    readonly property bool withProfiles: kind === Theme.WindowKind.Profiles
    // No profile stays as long as the window.
    readonly property bool canClose: kind !== Theme.WindowKind.NoProfile
    readonly property string closeTarget: withProfiles ? selectedProfile : qsTr("Guest")
    readonly property bool locked: withProfiles && profileLocked
    readonly property bool placeShown: place === PlaceButtons.Place.Settings
                                       || place === PlaceButtons.Place.Records && !locked
    readonly property string colorId: covered || kind === Theme.WindowKind.NoProfile ? noProfileColor
                                     : kind === Theme.WindowKind.Guest ? guestColor : profileColor
    readonly property var chrome: ProfileIcons.chrome(modeIcon,
                                                      withProfiles && !covered ? profilePicture : "", colorId)
    readonly property string modeIcon: covered || kind === Theme.WindowKind.NoProfile ? noProfileIcon
                                     : kind === Theme.WindowKind.Guest ? guestIcon : Theme.defaultIcon(kind)
    readonly property color deep: chrome.deep
    readonly property color base: chrome.base
    readonly property string modeName: {
        if (covered || kind === Theme.WindowKind.NoProfile)
            return qsTr("No profile: nothing saved")
        if (kind === Theme.WindowKind.Guest)
            return width < 700 ? qsTr("Guest") : qsTr("Guest: kept until you close this window")
        if (locked)
            return (lockPage.done ? qsTr("%1: locked, encrypted on disk")
                                  : qsTr("%1: not locked yet")).arg(selectedProfile)
        return (width < 700 ? qsTr("%1: encrypted") : qsTr("%1: encrypted on disk")).arg(selectedProfile)
    }
    readonly property string modeGlyph: withProfiles
                                        ? "disk"
                                        : ""
    readonly property string explanation: {
        switch (kind) {
        case Theme.WindowKind.Profiles:
            return qsTr("Kept on disk, encrypted, for this profile. Each site is forgotten a week after its last visit")
        case Theme.WindowKind.Guest:
            return Words.guestExplanation()
        default:
            return Words.noProfileExplanation()
        }
    }

    // When there is only room for one side again, that is the page.
    onOneSideChanged: turned = false

    AppMenu {
        id: appMenu

        deep: view.deep
        canOpenTab: view.canAddTabs && !view.locked && !view.covered
        canFind: hasSource && view.hasPage
        canSizePage: view.sizing
        pageSizePercent: view.pageSizePercent
        onPageSizeRequested: step => view.pageSizeRequested(step)
        onFindRequested: view.findRequested()
        hasSource: !view.locked && !view.placeShown && !view.covered
        sourceShown: view.sides.source
        hasSettings: view.hasSettings && !view.covered
        onNewTabRequested: view.newTabRequested()
        onNewWindowRequested: view.newWindowRequested()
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

    Shortcut {
        sequence: "Ctrl+N"
        enabled: view.visible
        autoRepeat: false
        onActivated: {
            view.closeMenu()
            view.newWindowRequested()
        }
    }
    Shortcut {
        sequence: "F10"
        enabled: view.visible && !view.pageOnly
        autoRepeat: false
        onActivated: view.toggleMenu()
    }
    GridLayout {
        anchors.fill: parent
        columns: 2
        columnSpacing: 0
        rowSpacing: 0

        ProfileColumn {
            id: profileColumn
            visible: !view.pageOnly

            entries: view.profileEntries
            color: view.base
            selectedBorder: view.deep
            canLockAll: view.canLockAll
            onMarkPressed: (byKeyboard) => view.aboutRequested(byKeyboard)
            Layout.rowSpan: 2
            Layout.fillHeight: true
            Layout.preferredWidth: implicitWidth
            onChosen: (kind, name) => {
                if (kind === Theme.WindowKind.NoProfile)
                    view.noProfileChosen()
                else if (kind === Theme.WindowKind.Guest)
                    view.guestChosen()
                else
                    view.profileChosen(name)
            }
            onAddRequested: view.addProfileRequested()
            onLockAllRequested: view.lockAllRequested()
        }

        TopRow {
            id: top
            visible: !view.pageOnly

            Layout.fillWidth: true
            color: view.base
            deep: view.deep
            menu: appMenu
            compact: view.narrow
            browsing: !view.covered && !view.locked
            status: view.modeName
            glyph: view.covered ? "" : view.locked ? (lockPage.done ? "lock" : "unlock") : view.modeGlyph
            explained: view.explained && browsing
            explanation: view.covered ? "" : view.locked ? view.lockReason : view.explanation
            onTabChosen: (tabId) => view.tabChosen(tabId)
            onTabCloseRequested: (tabId) => view.tabCloseRequested(tabId)
            onTabMoved: (tabId, row) => view.tabMoved(tabId, row)
            onNewTabRequested: view.newTabRequested()
            onExplanationToggled: view.explanationToggled()
        }
        Item {
            id: coverSlot

            visible: view.covered
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
        ScrollArea {
            id: rightArea

            visible: !view.covered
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

                    LockPage {
                        id: lockPage

                        handle: view.selectedProfile
                        actionFill: view.deep
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        onUnlockRequested: (password) => view.unlockRequested(password)
                        onLockRequested: view.lockRequested()
                        onDeleteRequested: (id, handle) => view.deleteRequested(id, handle)
                        onManagementCanceled: view.managementCanceled()
                    }
                }

                ColumnLayout {
                    id: browsingContent

                    anchors.fill: parent
                    visible: !view.locked || view.placeShown
                    spacing: 0

                    AddressRow {
                        id: addressRow
                        canSizePage: view.sizing
                        pageSizePercent: view.pageSizePercent
                        onResetSizeRequested: view.pageSizeRequested(0)

                        visible: !view.placeShown && !view.pageOnly
                        showConnector: view.hasSettings && view.sides.page && view.sides.source
                        connectorLines: view.connectorLines
                        onConnectorLinesRequested: (shown) => view.connectorLinesRequested(shown)
                        showClose: view.canClose
                        closeTarget: view.closeTarget
                        showRecords: view.hasRecords
                        showSettings: view.hasSettings
                        Layout.fillWidth: true
                        onBackRequested: view.backRequested()
                        onForwardRequested: view.forwardRequested()
                        onReloadRequested: view.reloadRequested()
                        onStopRequested: view.stopRequested()
                        onAddressEntered: (text) => view.addressEntered(text)
                        onAddressLeft: view.addressLeft()
                        onProfileCloseRequested: view.profileCloseRequested()
                        onRecordsRequested: view.recordsRequested()
                        onSettingsRequested: view.settingsRequested()
                    }

                    PlaceRow {
                        id: placeRow

                        visible: view.placeShown
                        backLabel: qsTr("Back")
                        place: view.place
                        showClose: view.canClose && !view.locked
                        closeTarget: view.closeTarget
                        showRecords: view.hasRecords && !view.locked
                        showSettings: view.hasSettings
                        Layout.fillWidth: true
                        onBackRequested: view.placeLeft()
                        onProfileCloseRequested: view.profileCloseRequested()
                        onRecordsRequested: view.recordsRequested()
                        onSettingsRequested: view.settingsRequested()
                    }

                    InfoBar {
                        visible: view.explained && !view.locked && !view.pageOnly
                        text: view.explanation
                        Layout.fillWidth: true
                    }

                    PopupNotice {
                        visible: view.popupBlocked && view.popupNotice && !view.placeShown && !view.pageOnly
                        actionFill: view.deep
                        Layout.fillWidth: true
                        onOpenRequested: view.popupOpenRequested()
                        onDismissed: view.popupDismissed()
                    }

                    // Not a layout, which keeps its height when the last strip is hidden. It
                    // can say what a profile does, so it isn't shown while that is locked.
                    Column {
                        id: stripSlot

                        visible: !view.locked && !view.pageOnly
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
                        pageOnly: view.pageOnly
                        connectorLines: view.connectorLines
                        showSource: view.sides.source
                        oneSide: view.oneSide
                        glimpse: view.narrow ? "" : view.glimpse
                        onCloseSourceRequested: (reason) => view.closeSource(reason)
                        onOpenSourceRequested: (reason) => view.openSource(reason)

                        pageActions: FindBar {
                            id: findBar

                            visible: view.findOpen && view.hasPage && !view.locked
                            anchors.right: parent.right
                            width: Math.min(implicitWidth, parent.width)
                            words: visible ? view.findText : ""
                            count: view.findCount
                            current: view.findIndex
                            onEdited: text => view.findEdited(text)
                            onStep: forward => view.findStepRequested(forward)
                            onDismissed: view.findCloseRequested()
                            // Equal words in different tabs must not share Undo.
                            Connections {
                                target: view
                                function onActiveTabChanged() { findBar.replaceWords() }
                                function onProfileIdChanged() { findBar.replaceWords() }
                                function onKindChanged() { findBar.replaceWords() }
                            }
                        }
                        Item {
                            id: pageSlot

                            anchors.fill: parent
                            visible: view.hasPage
                        }
                        EmptyPane {
                            anchors.fill: parent
                            visible: !view.hasPage
                            color: Theme.emptyPage
                            title: view.kind === Theme.WindowKind.Guest ? qsTr("Guest")
                                 : view.withProfiles ? qsTr("%1 is unlocked").arg(view.selectedProfile)
                                                     : qsTr("No profile")
                            picture: view.withProfiles ? view.profilePicture : ""
                            text: view.withProfiles
                                  ? qsTr("Wakaba remembers sites in this profile because you unlocked it.")
                                  : view.explanation
                            moreText: view.withProfiles ? qsTr("%1.").arg(view.explanation) : ""
                            hint: view.kind === Theme.WindowKind.Guest
                                  ? qsTr("Guest starts fresh in every window.")
                                  : view.withProfiles && view.hasRecords
                                    ? qsTr("To forget a site sooner, open Site records.") : ""
                        }
                    }
                }
            }
        }
    }
    FullScreenNotice {
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 44 }
        width: Math.min(implicitWidth, parent.width - 32)
        active: view.pageOnly
        site: view.fullScreenSite
        entry: view.fullScreenNoticeId
        z: 1
    }
}
