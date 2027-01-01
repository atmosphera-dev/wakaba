// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import "Records.js" as Records
import "Words.js" as Words

// Everything Wakaba keeps about one site, and the way to forget it. What it doesn't
// know is left out.
LeafColumn {
    id: details

    property SiteRecord record: null
    // Whether it is kept in memory only.
    property bool guest: false
    // Whether to ask before forgetting it, and how that goes; see ForgetQuestion.
    property bool asking: false
    property int progress: ForgetQuestion.Progress.Idle
    property var language: Qt.locale()
    property bool historyUnavailable: false

    signal forgetRequested()
    signal kept()
    signal confirmed()

    readonly property string site: record?.site ?? ""
    readonly property list<string> hosts: Records.hostsOf(record?.visitedPages, site)
    readonly property string size: Records.sizeText(record?.storedSize, language)

    component EntryText: UiText {
        color: palette.text
        verticalAlignment: Text.AlignTop
        topPadding: 1
        lineHeight: 25
        lineHeightMode: Text.FixedHeight
        Layout.preferredHeight: lineCount * lineHeight
        Layout.alignment: Qt.AlignTop
    }
    component Entry: ColumnLayout {
        id: entry

        property string title
        property string value

        visible: value !== ""
        spacing: 0

        RowLayout {
            spacing: 14
            Layout.topMargin: 8
            Layout.bottomMargin: 8

            EntryText {
                text: entry.title
                font: Theme.strongFont
                Layout.preferredWidth: 132
                Accessible.ignored: true
            }
            EntryText {
                text: entry.value
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                Accessible.role: Accessible.StaticText
                Accessible.name: entry.title + ": " + entry.value
            }
        }
        Rectangle {
            color: Theme.line
            Layout.fillWidth: true
            Layout.preferredHeight: 1
        }
    }

    LeafText {
        visible: details.hosts.length > 0
        Layout.topMargin: 0
        words: details.hosts.length === 1 ? qsTr("One record for %1.")
             : details.hosts.length === 2 ? qsTr("One record for %1 and %2.")
             : qsTr("One record for %1.")
        values: details.hosts.length < 3 ? details.hosts : [Words.listed(details.hosts, 3)]
    }
    Rectangle {
        color: Theme.line
        visible: details.hosts.length > 0
        Layout.topMargin: 8
        Layout.fillWidth: true
        Layout.preferredHeight: 1
    }
    Entry {
        title: qsTr("History")
        value: Records.historyText(details.record?.visitedPages)
    }
    LeafNote {
        visible: details.historyUnavailable
        words: qsTr("Wakaba cannot list the pages you visited yet.")
    }
    Entry {
        title: qsTr("Cookies")
        value: Records.cookiesText(details.record?.cookieCount)
    }
    Entry {
        title: qsTr("Saved data")
        value: details.size === "" ? ""
             : details.guest ? qsTr("%1 in memory").arg(details.size)
                             : qsTr("%1 on this computer").arg(details.size)
    }
    RowLayout {
        visible: !details.asking && expiry.words !== ""
        spacing: 14
        Layout.topMargin: 14

        Icon {
            name: "guest"
            color: palette.text
        }
        LeafText {
            id: expiry

            words: details.guest
                   ? qsTr("Wakaba will forget all of this when you close this window.")
                   : Records.isDate(details.record?.forgetDate)
                     ? qsTr("Wakaba will forget all of this on %1 at %2 unless you visit again.")
                       .arg(Records.dayText(details.record.forgetDate, details.language))
                       .arg(Records.timeText(details.record.forgetDate, details.language))
                     : ""
            Layout.topMargin: 0
        }
    }
    LeafButton {
        id: forget

        visible: !details.asking
        glyph: "forget"
        text: qsTr("Forget %1").arg(details.site)
        ink: Theme.danger
        Layout.topMargin: 14
        Layout.maximumWidth: parent.width
        onClicked: details.forgetRequested()
    }
    ForgetQuestion {
        visible: details.asking
        section: true
        title: qsTr("Forget %1?").arg(details.site)
        words: qsTr("Everything above goes together. If you are signed in there, you will be signed out. This cannot be undone.")
        keepText: qsTr("Keep site")
        forgetText: qsTr("Forget %1").arg(details.site)
        progress: details.progress
        Layout.topMargin: 22
        onKept: details.kept()
        onConfirmed: details.confirmed()
    }
}
