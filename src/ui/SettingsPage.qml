// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import "Durations.js" as Durations

// The settings of a profile, and those shared by everyone on the computer. It shows
// the values it is given and reports the requested changes.
LeafPane {
    id: page
    glyph: "settings"
    title: qsTr("Settings")

    enum Scope {
        Profile,
        Global
    }

    // The profile. Without one these are the settings of No profile and Guest, or the global
    // ones if there are any.
    property string handle
    property string profileId
    property url picture
    property string sitesSummary
    property string downloadName
    property bool managementBusy
    property string managementProblem
    property var checkHandle
    signal renameRequested(string profileId, string handle, string newHandle)
    signal deleteRequested(string profileId, string handle)
    signal managementCanceled()

    enum PasswordResult { None, Done, WrongPassword, Failed, Unknown }
    property bool canChangePassword: false
    property bool changingPassword: false
    property int passwordResult: SettingsPage.PasswordResult.None
    signal changePasswordRequested(string profileId, PasswordHandover current, PasswordHandover next)

    enum Section { Overview, Sites, Options, Rename, Delete, Password }
    property int section: SettingsPage.Section.Overview
    readonly property bool passwordOpen: section === SettingsPage.Section.Password
    property bool passwordChanged: false
    readonly property bool managing: section === SettingsPage.Section.Rename
                                     || section === SettingsPage.Section.Delete || passwordOpen

    function openSection(to: int, byKeyboard: bool) {
        section = to
        returnButton.forceActiveFocus(byKeyboard ? Qt.TabFocusReason : Qt.OtherFocusReason)
    }

    function back(byKeyboard: bool) {
        if (managementBusy || (passwordOpen && changingPassword))
            return
        const previous = section
        const cancel = managing
        section = SettingsPage.Section.Overview
        const origin = previous === SettingsPage.Section.Sites ? sites
                     : previous === SettingsPage.Section.Options ? options
                     : previous === SettingsPage.Section.Password ? changePassword
                     : previous === SettingsPage.Section.Rename ? rename : remove
        origin.forceActiveFocus(byKeyboard ? Qt.TabFocusReason : Qt.OtherFocusReason)
        if (cancel)
            managementCanceled()
    }

    function summary() {
        const source = showSource ? qsTr("The source is on.") : qsTr("The source is off.")
        const lock = lockMinutes === 0 ? qsTr("The lock timer is off.")
                                      : qsTr("The profile locks after %1 without use.")
                                          .arg(Durations.durationText(lockMinutes))
        const local = homeDomains ? qsTr("Support for .home is on.") : qsTr("Support for .home is off.")
        return qsTr("%1 %2 %3").arg(source).arg(lock).arg(local)
    }

    function resetSection() {
        section = SettingsPage.Section.Overview
        passwordChanged = false
    }

    onProfileIdChanged: resetSection()
    onHandleChanged: resetSection()
    onVisibleChanged: if (!visible) resetSection()
    onCanChangePasswordChanged: if (!canChangePassword && passwordOpen) resetSection()
    onSectionChanged: passwordChanged = false
    onGlobalChanged: if (global) resetSection()
    Keys.onEscapePressed: event => {
        event.accepted = section !== SettingsPage.Section.Overview
        if (event.accepted)
            back(true)
    }
    // A SiteSettings supplied by the owner of the unlocked profile.
    property Component siteLists
    property int scope: SettingsPage.Scope.Profile
    property bool timesOpen: false
    property bool showSource: true
    signal sourceRequested(bool shown)
    signal pickerRequested()
    signal colorPickerRequested()

    // After how many minutes without use the profile locks, and what there is to
    // choose from. 0 means never.
    property int lockMinutes: 15
    property list<int> lockChoices
    // Whether it also locks with the computer: sleep, screen lock, another user.
    property bool lockWithComputer: true
    property bool showComputerLock: true
    property string lockProblem
    property string popupProblem
    property string homeDomainsProblem
    property string sourceProblem
    // Only about pages a site tries to open. Other blocks are always shown.
    property bool showPopupNotice: true
    property bool homeDomains: false

    // The global settings, in groups with glyph, title, text and settings. Every
    // setting has key, title, glyph, text, on, source and reason, and locked if it can't
    // be changed for another reason than a parent; see SettingSwitch.
    property var groups: []
    property int chosenGroup: 0

    signal lockMinutesRequested(int minutes)
    signal lockWithComputerRequested(bool on)
    signal popupNoticeRequested(bool on)
    signal homeDomainsRequested(bool on)
    signal globalSettingRequested(string key, bool on)

    readonly property bool hasProfile: handle !== ""
    readonly property bool global: groups.length > 0
                                   && (scope === SettingsPage.Scope.Global || !hasProfile)
    readonly property var group: groups[chosenGroup] ?? null

    ChangePasswordPage {
        anchors.fill: parent
        visible: page.passwordOpen && page.canChangePassword && page.hasProfile
        handle: page.handle
        busy: page.managementBusy || page.changingPassword
        result: page.passwordResult
        onCanceled: byKeyboard => page.back(byKeyboard)
        onRequested: (current, next) => page.changePasswordRequested(page.profileId, current, next)
        onDone: {
            page.section = SettingsPage.Section.Overview
            page.passwordChanged = true
            changePassword.forceActiveFocus(Qt.OtherFocusReason)
        }
    }
    ProfileAction {
        anchors.fill: parent
        visible: page.managing && !page.passwordOpen
        profileId: page.profileId
        handle: page.handle
        picture: page.picture
        downloadName: page.downloadName
        busy: page.managementBusy || page.changingPassword
        problem: page.managementProblem
        renaming: page.section === SettingsPage.Section.Rename
        checkHandle: page.checkHandle
        onCanceled: byKeyboard => page.back(byKeyboard)
        onDeleteRequested: (id, handle) => page.deleteRequested(id, handle)
        onRenameRequested: (id, handle, next) => page.renameRequested(id, handle, next)
    }
    LeafColumn {
        visible: !page.managing
        anchors.fill: parent
        widest: Theme.sheetWidth

        ColumnLayout {
            spacing: 0
            Flow {
                visible: page.hasProfile && page.groups.length > 0
                         && page.section === SettingsPage.Section.Overview
                spacing: 6
                Layout.fillWidth: true
                Layout.bottomMargin: 32
                Accessible.role: Accessible.PageTabList

                component ScopeButton: FlatButton {
                    property bool chosen: false

                    horizontalPadding: 14
                    font: Theme.noticeFont
                    width: Math.min(implicitWidth, parent?.width ?? implicitWidth)
                    ink: chosen ? Theme.onDeep : Theme.ink
                    fill: chosen ? Theme.blue : "transparent"
                    Accessible.role: Accessible.PageTab
                    Accessible.selected: chosen
                }

                ScopeButton {
                    glyph: "book"
                    text: qsTr("Profile: %1").arg(page.handle)
                    chosen: !page.global
                    onClicked: page.scope = SettingsPage.Scope.Profile
                }
                ScopeButton {
                    visible: page.groups.length > 0
                    glyph: "globe"
                    text: qsTr("Global settings")
                    chosen: page.global
                    onClicked: page.scope = SettingsPage.Scope.Global
                }
            }

            ColumnLayout {
                visible: !page.global
                spacing: 0

                ColumnLayout {
                    visible: page.hasProfile && page.section === SettingsPage.Section.Overview
                    spacing: 0
                    LeafHeading { text: qsTr("Profile settings") }
                    ProfileIdentity {
                        handle: page.handle
                        picture: page.picture
                    }
                    Flow {
                        Layout.fillWidth: true
                        Layout.topMargin: 18
                        spacing: 12
                        LeafButton {
                            id: rename
                            enabled: !page.changingPassword
                            text: qsTr("Change handle")
                            glyph: "pencil"
                            onClicked: page.section = SettingsPage.Section.Rename
                        }
                        LeafButton {
                            text: qsTr("Pick an icon")
                            glyph: "picture"
                            onClicked: page.pickerRequested()
                        }
                        LeafButton {
                            text: qsTr("Pick a color")
                            glyph: "palette"
                            onClicked: page.colorPickerRequested()
                        }
                        LeafButton {
                            id: changePassword
                            visible: page.canChangePassword
                            enabled: !page.changingPassword && !page.managementBusy && page.profileId !== ""
                            text: qsTr("Change password")
                            glyph: "lock"
                            onClicked: page.section = SettingsPage.Section.Password
                        }
                    }
                    LeafText {
                        visible: page.passwordChanged && !page.global
                        words: qsTr("Your new password works from now on.")
                        onVisibleChanged: if (visible) Accessible.announce(words, Accessible.Polite)
                    }
                    LeafHeading {
                        section: true
                        text: qsTr("Browsing")
                        Layout.topMargin: 32
                        Layout.bottomMargin: 12
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: links.implicitHeight + 2 * border.width
                        color: Theme.card
                        radius: Theme.controlRadius
                        border.color: Theme.quietButtonBorder
                        ColumnLayout {
                            id: links
                            anchors.fill: parent
                            anchors.margins: parent.border.width
                            spacing: 0
                            ProfileLink {
                                id: sites
                                text: qsTr("Sites for %1").arg(page.handle)
                                summary: page.sitesSummary
                                onClicked: page.openSection(SettingsPage.Section.Sites, visualFocus)
                            }
                            LeafRule {
                                Layout.topMargin: 0
                                Layout.bottomMargin: 0
                            }
                            ProfileLink {
                                id: options
                                text: qsTr("Source, locking and pop-ups")
                                summary: page.summary()
                                onClicked: page.openSection(SettingsPage.Section.Options, visualFocus)
                            }
                        }
                    }
                    LeafRule { Layout.topMargin: 40 }
                    DeleteProfileButton {
                        id: remove
                        enabled: !page.changingPassword
                        onClicked: page.section = SettingsPage.Section.Delete
                    }
                }
                LeafButton {
                    id: returnButton
                    visible: page.section !== SettingsPage.Section.Overview
                    text: qsTr("Back to profile settings")
                    glyph: "back"
                    horizontalPadding: Theme.controlPadding
                    edge: "transparent"
                    fill: "transparent"
                    Layout.bottomMargin: 12
                    onClicked: page.back(visualFocus)
                    ProfileNavigationPress {}
                }
                Loader {
                    active: page.hasProfile && page.siteLists !== null
                    visible: active && page.section === SettingsPage.Section.Sites
                    sourceComponent: page.siteLists
                    Layout.fillWidth: true
                }
            }
            ColumnLayout {
                visible: !page.global && (!page.hasProfile || page.section === SettingsPage.Section.Options)
                spacing: 0
                LeafHeading {
                    text: page.hasProfile ? options.text : qsTr("Settings for Guest and No profile")
                }
                LeafText {
                    visible: !page.hasProfile
                    words: qsTr("Everyone on this computer shares these choices.")
                }
                Flow {
                    visible: !page.hasProfile
                    Layout.fillWidth: true
                    Layout.topMargin: 14
                    spacing: 12
                    LeafButton {
                        text: qsTr("Pick an icon")
                        glyph: "picture"
                        onClicked: page.pickerRequested()
                    }
                    LeafButton {
                        text: qsTr("Pick a color")
                        glyph: "palette"
                        onClicked: page.colorPickerRequested()
                    }
                }
                LeafHeading {
                    section: true
                    text: qsTr("Source")
                    Layout.topMargin: 24
                }
                SettingSwitch {
                    words: qsTr("Show the source beside the page")
                    on: page.showSource
                    onChangeRequested: (on) => page.sourceRequested(on)
                }
                LeafNote {
                    words: qsTr("This applies to all these windows now and next time. The menu changes only this window.")
                }
                ProblemText {
                    text: page.sourceProblem
                    Layout.fillWidth: true
                    onTextChanged: if (text !== "") announce()
                }
                LeafHeading {
                    visible: page.hasProfile
                    section: true
                    text: qsTr("Locking")
                    Layout.topMargin: 30
                    Layout.bottomMargin: 10
                }
                Item {
                    visible: page.hasProfile
                    Layout.fillWidth: true
                    implicitHeight: times.implicitHeight

                    ExpandedBox {
                        anchors.fill: parent
                        visible: page.timesOpen
                        headerHeight: timeLink.height
                    }
                    ColumnLayout {
                        id: times
                        anchors.fill: parent
                        spacing: 0

                        SettingLink {
                            id: timeLink

                            text: qsTr("Lock after no use")
                            value: Durations.durationText(page.lockMinutes)
                            chosen: page.timesOpen
                            framed: !chosen
                            onClicked: {
                                page.timesOpen = !page.timesOpen
                                if (page.timesOpen)
                                    lockTimes.focusChosen()
                            }
                        }
                        ChoiceList {
                            id: lockTimes

                            visible: page.timesOpen
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            label: qsTr("Lock after")
                            choices: page.lockChoices.map(Durations.durationText)
                            chosen: page.lockChoices.indexOf(page.lockMinutes)
                            onChoiceRequested: (index) => page.lockMinutesRequested(page.lockChoices[index])
                        }
                    }
                }
                LeafNote {
                    visible: page.hasProfile && page.timesOpen && page.lockChoices.includes(0)
                    words: qsTr("\"Never\" turns off the timer. Other locks still work.")
                }
                ProblemText {
                    text: page.lockProblem
                    Layout.fillWidth: true
                    onTextChanged: if (text !== "") announce()
                }
                SettingSwitch {
                    visible: page.hasProfile && page.showComputerLock
                    words: qsTr("Lock when the computer sleeps, the screen locks or someone switches users.")
                    on: page.lockWithComputer
                    onChangeRequested: (on) => page.lockWithComputerRequested(on)
                }
                LeafNote {
                    visible: page.hasProfile
                    words: qsTr("Closing Wakaba always locks this profile.")
                }
                LeafHeading {
                    visible: page.hasProfile
                    section: true
                    text: qsTr("Pop-ups")
                    Layout.topMargin: 30
                    Layout.bottomMargin: 10
                }
                SettingSwitch {
                    visible: page.hasProfile
                    words: qsTr("Show a notice when a site tries to open another page.")
                    on: page.showPopupNotice
                    onChangeRequested: (on) => page.popupNoticeRequested(on)
                }
                ProblemText {
                    text: page.popupProblem
                    Layout.fillWidth: true
                    onTextChanged: if (text !== "") announce()
                }
                LeafHeading {
                    visible: page.hasProfile
                    section: true
                    text: qsTr("Local addresses")
                    Layout.topMargin: 30
                    Layout.bottomMargin: 10
                }
                SettingSwitch {
                    visible: page.hasProfile
                    words: qsTr("Support .home local domains")
                    on: page.homeDomains
                    onChangeRequested: (on) => page.homeDomainsRequested(on)
                }
                LeafNote {
                    visible: page.hasProfile
                    words: qsTr("Addresses like search.home open over HTTP, which does not encrypt data on the way.")
                }
                ProblemText {
                    visible: page.hasProfile && text !== ""
                    text: page.homeDomainsProblem
                    Layout.fillWidth: true
                    onTextChanged: if (page.hasProfile && text !== "") announce()
                }
            }

            ColumnLayout {
                visible: page.global
                spacing: 0

                LeafHeading {
                    text: qsTr("Global settings")
                }
                LeafText {
                    words: qsTr("Shared by everyone on this computer.")
                }
                Repeater {
                    // A number, so that a new value doesn't make everything anew.
                    model: page.groups.length

                    ColumnLayout {
                        id: entry

                        required property int index
                        readonly property var group: page.groups[index] ?? {}

                        spacing: 0

                        LeafHeading {
                            visible: text !== ""
                            section: true
                            text: entry.group.section ?? ""
                            Layout.topMargin: 30
                            Layout.bottomMargin: 10
                        }
                        SettingLink {
                            glyph: entry.group.glyph ?? ""
                            text: entry.group.title ?? ""
                            chosen: entry.index === page.chosenGroup
                            onClicked: page.chosenGroup = entry.index
                        }
                    }
                }
                LeafNote {
                    visible: page.groups.length > 0
                    words: qsTr("You can change a setting unless your parent has locked it.")
                }
            }
        }
        ColumnLayout {
            spacing: 0
            Layout.topMargin: 24
            visible: page.global

            LeafHeading {
                text: page.group?.title ?? qsTr("Nothing here yet")
            }
            LeafText {
                visible: words !== ""
                words: page.group ? page.group.text ?? "" : qsTr("Wakaba has no global settings yet.")
            }
            Repeater {
                model: page.global ? page.group?.settings.length ?? 0 : 0

                ColumnLayout {
                    id: item

                    required property int index
                    readonly property var setting: page.group?.settings[index] ?? {}

                    spacing: 0

                    LeafRule {}
                    LeafHeading {
                        section: true
                        glyph: item.setting.glyph ?? ""
                        glyphSize: 23
                        text: item.setting.title ?? ""
                        Layout.bottomMargin: 10
                    }
                    SettingSwitch {
                        words: item.setting.text ?? ""
                        on: item.setting.on ?? false
                        source: item.setting.source ?? SettingSwitch.Source.Default
                        locked: item.setting.locked
                                ?? item.setting.source === SettingSwitch.Source.Parent
                        reason: item.setting.reason ?? ""
                        sideMargin: 0
                        onChangeRequested: (on) => page.globalSettingRequested(item.setting.key, on)
                    }
                }
            }
        }
    }
}
