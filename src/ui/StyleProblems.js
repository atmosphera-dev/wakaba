// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

// Says what is wrong with a typed style; see StyleModel.ProblemRole.
function words(problem, property) {
    switch (problem) {
    case "color":
        return qsTr("That is not a color")
    case "size":
        return qsTr("That is not a size")
    case "property":
        return qsTr("CSS has no %1").arg(property)
    case "line":
        return qsTr("Write it like letter-spacing: 3px")
    default:
        return qsTr("That doesn't work here")
    }
}
