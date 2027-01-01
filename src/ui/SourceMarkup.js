// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

// Text as styled text, unchanged to the eye: nothing in it is read as markup, and
// white space stays. A run of spaces ends in an ordinary one so lines can break.
function escaped(text) {
    return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
               .replace(/"/g, "&quot;")
               .replace(/\t/g, "    ")
               .replace(/ +/g, (run) => "&nbsp;".repeat(run.length - 1) + " ")
               .replace(/\r?\n/g, "<br>")
}

// One span of a source line; colors has a color for tag, attribute and wrong.
function spanMarkup(span, colors) {
    if (span.text === "")
        return ""
    const text = escaped(span.text)
    if (span.wrong)
        return "<b><font color=\"" + colors.wrong + "\">" + text + "</font></b>"
    switch (span.kind) {
    case "tag":
    case "attribute":
        return "<b><font color=\"" + colors[span.kind] + "\">" + text + "</font></b>"
    case "fold":
        return "<a href=\"fold\">" + text + "</a>"
    default:
        return text
    }
}

function lineMarkup(spans, colors) {
    return Array.from(spans, (span) => spanMarkup(span, colors)).join("")
}

function plainText(spans) {
    return Array.from(spans, (span) => span.text).join("")
}

// Whether a line is nothing but a fold, which is then shown as a button.
function isFoldOnly(spans) {
    return spans.length === 1 && spans[0].kind === "fold"
}
