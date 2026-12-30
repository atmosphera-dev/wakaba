// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

// Why a profile is locked, in words. The reasons are in the order of
// wakaba::ProfileSession::LockReason: none since Wakaba started, the kid, no use,
// sleep, the locked screen, another user, and closing the last window that had it.
function reasonText(reason, idleMinutes) {
    switch (reason) {
    case 1:
        return qsTr("You locked it")
    case 2:
        return idleMinutes > 0 ? qsTr("Locked after %1 without use").arg(minutesText(idleMinutes))
                               : qsTr("Locked after a while without use")
    case 3:
        return qsTr("Locked when the computer went to sleep")
    case 4:
        return qsTr("Locked together with the screen")
    case 5:
        return qsTr("Locked when someone else used the computer")
    case 6:
        return qsTr("Locked when its last window was closed")
    case 7:
        return qsTr("Locked because Wakaba could not read or save this profile")
    default:
        return qsTr("Every profile is locked when Wakaba starts")
    }
}

function minutesText(minutes) {
    const hours = minutes / 60
    if (Number.isInteger(hours))
        return hours === 1 ? qsTr("1 hour") : qsTr("%1 hours").arg(hours)
    return minutes === 1 ? qsTr("1 minute") : qsTr("%1 minutes").arg(minutes)
}
