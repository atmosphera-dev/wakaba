// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

// A length of time in words. 0 minutes means that it never ends.
function durationText(minutes) {
    if (minutes <= 0)
        return qsTr("Never")
    if (minutes % 60 === 0)
        return minutes === 60 ? qsTr("1 hour") : qsTr("%1 hours").arg(minutes / 60)
    return minutes === 1 ? qsTr("1 minute") : qsTr("%1 minutes").arg(minutes)
}
