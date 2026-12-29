// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QSet>
#include <QUuid>

namespace wakaba {

inline int profilePagePatience(QSet<QUuid> &waited, const QUuid &profile, int ordinaryPatience)
{
    const bool first = !waited.contains(profile);
    waited.insert(profile);
    // Alloy's many synchronous store writes can hold up a fresh password
    // profile's first page, including in 0.3.3. Await the same navigation with
    // the existing one-minute follow-up; never retry or reload it.
    return first ? ordinaryPatience + 60'000 : ordinaryPatience;
}

} // namespace wakaba
