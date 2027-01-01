// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQml

// Everything that is kept about one site, with the roles of the model. All but the
// site can be undefined, for what is not known.
QtObject {
    required property int index
    // The registrable domain.
    required property string site
    // When it was last visited, and when it will be forgotten.
    required property var lastVisit
    required property var forgetDate
    // The visited pages, each with a title and an address.
    required property var visitedPages
    required property var cookieCount
    // In bytes.
    required property var storedSize
}
