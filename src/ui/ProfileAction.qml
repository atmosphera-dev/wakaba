// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts

import "Fields.js" as Fields

// Both entrances to deletion use exactly the same confirmation.
LeafColumn {
    id: form

    required property string profileId
    required property string handle
    required property url picture
    required property string downloadName
    required property bool busy
    required property string problem
    property bool locked: false
    // Set only for a deletion already confirmed and partially carried out.
    property bool retryOnly: false
    property bool renaming: false
    property var checkHandle
    property bool tried: false

    signal canceled(bool byKeyboard)
    signal deleteRequested(string profileId, string handle)
    signal renameRequested(string profileId, string handle, string newHandle)

    readonly property bool ready: visible && enabled && !busy && profileId !== "" && handle !== ""
    readonly property bool canDelete: ready && !renaming && (retryOnly || input.text === handle)
    // Another window can change who has a handle, which nothing here hears of.
    property int checks: 0
    readonly property int handleProblem: {
        void checks
        return validate(input.text)
    }

    function validate(candidate) {
        const check = checkHandle
        return visible && renaming && typeof check === "function"
                ? check(candidate) : CreateProfilePage.HandleProblem.None
    }

    function save() {
        if (!ready || !renaming || input.text === handle || typeof checkHandle !== "function")
            return
        tried = true
        ++checks
        if (handleProblem === CreateProfilePage.HandleProblem.None)
            renameRequested(profileId, handle, input.text)
        else {
            input.forceActiveFocus()
            warning.announce()
        }
    }

    function reset() {
        tried = false
        Fields.replaceText(input, visible && renaming ? handle : "")
        if (visible && retryOnly)
            destroyButton.forceActiveFocus(Qt.OtherFocusReason)
        else if (visible) {
            input.forceActiveFocus()
            input.selectAll()
        }
    }

    widest: Theme.sheetWidth
    onVisibleChanged: reset()
    onRenamingChanged: reset()
    onRetryOnlyChanged: reset()
    onProfileIdChanged: reset()
    onHandleChanged: reset()
    Keys.onEscapePressed: if (!busy && !retryOnly) canceled(true)

    LeafButton {
        visible: !form.retryOnly
        glyph: "back"
        text: form.locked ? qsTr("Back to unlock") : qsTr("Back to profile settings")
        fill: "transparent"
        edge: "transparent"
        horizontalPadding: Theme.controlPadding
        enabled: !form.busy
        Layout.bottomMargin: 12
        onClicked: form.canceled(visualFocus)
        ProfileNavigationPress {}
    }
    LeafHeading {
        text: form.renaming ? qsTr("Change handle") : qsTr("Delete this profile?")
    }
    ProfileIdentity {
        handle: form.handle
        picture: form.picture
    }
    LeafText {
        visible: !form.renaming && !form.retryOnly
        words: form.locked ? qsTr("Wakaba will delete %1 and everything in it.")
                           : qsTr("Wakaba will close every tab in %1 and delete the profile and everything in it.")
        values: [form.handle]
        Layout.topMargin: 18
    }
    LeafText {
        visible: !form.renaming && !form.retryOnly && form.downloadName !== ""
        words: qsTr("Wakaba will stop saving %1.")
        values: [form.downloadName]
    }
    LeafText {
        visible: !form.renaming && !form.retryOnly
        words: qsTr("This is permanent. Nobody can bring it back.")
    }
    UiText {
        id: prompt
        visible: !form.retryOnly
        text: form.renaming ? qsTr("New handle") : qsTr("Type %1 to confirm").arg(form.handle)
        font: Theme.leafStrongFont
        wrapMode: Text.Wrap
        Layout.fillWidth: true
        Layout.topMargin: 22
        Layout.bottomMargin: 8
        Accessible.ignored: true
    }
    TextBox {
        id: input
        visible: !form.retryOnly
        label: prompt.text
        readOnly: form.busy
        Layout.fillWidth: true
        Accessible.description: warning.text || form.problem
        onAccepted: if (form.renaming) form.save()
    }
    HandleProblemText {
        id: warning
        problem: form.handleProblem
        tried: form.tried
        Layout.topMargin: 8
    }
    LeafNote {
        visible: form.renaming
        words: qsTr("Others can see the handle and picture even when the profile is locked.")
    }
    ProblemText {
        id: failure
        text: form.problem || (form.retryOnly
              ? qsTr("Wakaba couldn't delete all the files for %1. Try again.").arg(form.handle) : "")
        Layout.topMargin: 10
        onTextChanged: if (visible && text !== "") announce()
    }
    Flow {
        Layout.fillWidth: true
        Layout.topMargin: 28
        spacing: 12
        LeafButton {
            visible: form.renaming
            look: LeafButton.Look.Main
            text: form.busy ? qsTr("Saving...") : qsTr("Save handle")
            enabled: form.ready && input.text !== form.handle
            onClicked: form.save()
        }
        LeafButton {
            visible: !form.retryOnly
            text: qsTr("Cancel")
            enabled: !form.busy
            onClicked: form.canceled(visualFocus)
            ProfileNavigationPress {}
        }
        LeafButton {
            id: destroyButton
            visible: !form.renaming
            glyph: "forget"
            text: form.busy ? qsTr("Deleting...") : qsTr("Delete %1 for good").arg(form.handle)
            width: Math.min(implicitWidth, parent.width)
            look: LeafButton.Look.Danger
            fill: enabled ? Theme.danger : Theme.quietButton
            enabled: form.canDelete
            Accessible.description: failure.text
            onClicked: if (form.canDelete) form.deleteRequested(form.profileId, form.handle)
        }
    }
}
