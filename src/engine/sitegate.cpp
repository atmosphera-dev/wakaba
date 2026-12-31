// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sitegate.h"

#include <QMutexLocker>

namespace wakaba {

void SiteGate::setLists(const SiteLists &lists)
{
    const QMutexLocker lock(&m_mutex);
    m_lists = lists;
}

// Only shares them, so nobody waits while an address is looked at.
SiteLists SiteGate::lists() const
{
    const QMutexLocker lock(&m_mutex);
    return m_lists;
}

SiteAnswer SiteGate::page(const QUrl &address) const
{
    return answerForPage(lists(), address);
}

bool SiteGate::refusesParts() const
{
    const QMutexLocker lock(&m_mutex);
    return !m_lists.blocked.isEmpty() || !m_lists.areReadable();
}

SiteAnswer SiteGate::part(const QUrl &address) const
{
    return answerForPart(lists(), address);
}

} // namespace wakaba
