// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "siterules.h"

#include <QMutex>

namespace wakaba {

// The lists of sites that count for the pages of one context. The user interface sets them, and
// Alloy's IO thread asks. Without a profile they stay empty, and everything opens.
class SiteGate
{
public:
    void setLists(const SiteLists &lists);

    SiteAnswer page(const QUrl &address) const;
    SiteAnswer part(const QUrl &address) const;
    // Whether part() can say no at all.
    bool refusesParts() const;

private:
    SiteLists lists() const;

    mutable QMutex m_mutex;
    SiteLists m_lists;
};

} // namespace wakaba
