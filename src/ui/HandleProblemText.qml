// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

ProblemText {
    required property int problem
    required property bool tried

    text: {
        switch (problem) {
        case CreateProfilePage.HandleProblem.Empty:
            return tried ? qsTr("Type a handle.") : ""
        case CreateProfilePage.HandleProblem.TooLong:
            return qsTr("This handle is too long.")
        case CreateProfilePage.HandleProblem.Unusable:
            return qsTr("This handle can't be used. Try other letters.")
        case CreateProfilePage.HandleProblem.Taken:
            return qsTr("Another profile has this handle.")
        default:
            return ""
        }
    }
}
