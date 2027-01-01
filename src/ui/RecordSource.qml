// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQml

// Finds one record in the model of site records, by its site. Keeps following it,
// so record becomes null when the site is forgotten.
Instantiator {
    id: source

    property string site

    // What the model says about the site, or null.
    property SiteRecord record: null

    function find() {
        let found = null
        for (let row = 0; row < count && !found; ++row) {
            const candidate = objectAt(row) as SiteRecord
            if (candidate?.site === site)
                found = candidate
        }
        record = found
    }

    onSiteChanged: find()
    onObjectAdded: Qt.callLater(find)
    onObjectRemoved: (index, object) => {
        if (object === record)
            record = null
    }

    delegate: SiteRecord {}
}
