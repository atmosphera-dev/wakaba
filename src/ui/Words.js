// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

function noProfileExplanation() {
    return qsTr("Nothing about your visits is saved. Back and Forward work until you close the tab.")
}

// Text as markup, so that nothing in it is taken for a tag.
function escaped(text) {
    return String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
                       .replace(/"/g, "&quot;")
}

// Puts the values in place of %1, %2 and so on. A value is never searched for
// further places.
function filled(template, values) {
    return template.replace(/%([1-9])/g, (place, number) => values[number - 1] ?? place)
}

// The same as markup, with the values in bold.
function filledBold(template, values) {
    return filled(escaped(template), values.map((value) => "<b>" + escaped(value) + "</b>"))
}

// "a", "a and b", "a, b and c". With more than most, the rest is only counted.
function listed(items, most) {
    if (items.length > most) {
        return qsTr("%1 and %2 more").arg(items.slice(0, most).join(", "))
                                     .arg(items.length - most)
    }
    if (items.length < 2)
        return items.join("")
    return qsTr("%1 and %2").arg(items.slice(0, -1).join(", ")).arg(items[items.length - 1])
}
