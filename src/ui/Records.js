// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library
.import QtQml as Qml

// How what Wakaba knows about a site is told. Everything can be unknown; that is
// then not told at all.

function isDate(value) {
    return value instanceof Date && !isNaN(value.getTime())
}

function dayText(date, locale) {
    return isDate(date) ? date.toLocaleDateString(locale, qsTr("MMM d")) : ""
}

function timeText(date, locale) {
    return isDate(date) ? date.toLocaleTimeString(locale, Qml.Locale.ShortFormat) : ""
}

// The host in an address, without the port.
function hostOf(address) {
    const found = /^[a-z][a-z0-9+.-]*:\/\/(?:[^\/?#@]*@)?(\[[^\]]*\]|[^\/?#:]*)/i.exec(address)
    return found ? found[1] : ""
}

// The hosts of the visited pages, if the name of the site alone doesn't say them.
function hostsOf(pages, site) {
    const hosts = []
    for (const page of pages ?? []) {
        const host = hostOf(page.address)
        if (host !== "" && !hosts.includes(host))
            hosts.push(host)
    }
    return hosts.length === 1 && hosts[0] === site ? [] : hosts
}

// A page by its title, or by its address if it has none.
function pageName(page) {
    return page.title || page.address.replace(/^https?:\/\//i, "")
}

// The visited pages: a few in one line, more of them one below the other.
function historyText(pages) {
    const names = (pages ?? []).map(pageName)
    if (names.length === 0)
        return ""
    if (names.length === 1)
        return qsTr("%1 (1 visited link)").replace("%1", () => names[0])
    const count = qsTr("%1 visited links").arg(names.length)
    if (names.length > 3)
        return count + "\n" + names.join("\n")
    return names.slice(0, -1).join(", ") + qsTr(" and ") + names[names.length - 1]
            + " (" + count + ")"
}

function cookiesText(count) {
    if (typeof count !== "number" || count < 0)
        return ""
    return count === 0 ? qsTr("No cookies") : count === 1 ? qsTr("1 cookie")
                                                          : qsTr("%1 cookies").arg(count)
}

function sizeText(bytes, locale) {
    if (typeof bytes !== "number" || bytes < 0)
        return ""
    return locale.formattedDataSize(bytes, 1, Qml.Locale.DataSizeTraditionalFormat)
}
