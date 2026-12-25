// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wakaba.Ui

// The setup with fake data. There is a profile called personal; the password "meow"
// is refused, and any other creates the profile.
SetupView {
    id: view

    // The passwords that were sent.
    property list<string> passwords

    // Puts the values where the frame has them.
    function settle() {
        if (creating)
            handle = "school"
    }

    function problemOf(text: string): int {
        const handle = text.trim()
        return handle === "" ? CreateProfilePage.HandleProblem.Empty
             : handle.length > 32 ? CreateProfilePage.HandleProblem.TooLong
             : handle.includes("\t") ? CreateProfilePage.HandleProblem.Unusable
             : handle.toLowerCase() === "personal" ? CreateProfilePage.HandleProblem.Taken
             : CreateProfilePage.HandleProblem.None
    }

    picture: Qt.resolvedUrl("pictures/school.svg")
    handleProblem: problemOf(handle)
    onStarted: creating = true
    onCanceled: creating = false
    onPictureRequested: picture = Qt.resolvedUrl("pictures/general.svg")
    onCreateRequested: (handle, password) => {
        passwords.push(backend.take(password))
        attempt = CreateProfilePage.Attempt.Working
        answer.start()
    }

    FakeBackend {
        id: backend
    }
    Timer {
        id: answer

        interval: 600
        onTriggered: {
            const refused = view.passwords[view.passwords.length - 1] === "meow"
            view.attempt = refused ? CreateProfilePage.Attempt.Failed
                                   : CreateProfilePage.Attempt.Idle
            view.creating = refused
        }
    }
}
