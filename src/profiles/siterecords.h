// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QUuid>

#include <functional>
#include <optional>
#include <chrono>

namespace wakaba {

// What a profile keeps about one site. Everything else it keeps belongs to one of
// these and goes away with it.
struct SiteRecord
{
    // The registrable domain, or the host for sites without one.
    QString site;
    // Nothing when the site was never visited itself, only used by others.
    std::optional<QDateTime> lastVisit;

    bool operator==(const SiteRecord &) const = default;
};

// A copied summary, not a continued right to read the record. Negative cookie
// counts mean unknown. Size excludes memory-only data and encryption overhead.
struct SiteRecordDetails
{
    qint64 storedSize = 0;
    int storedCookies = -1;
    int sessionCookies = -1;

    bool operator==(const SiteRecordDetails &) const = default;
};

// The site records of the profiles. Every question is answered once, and later.
class SiteRecords
{
public:
    // Nothing when they can't be read, for example because the profile is locked.
    using Listed = std::function<void(const std::optional<QList<SiteRecord>> &records)>;
    // Whether everything about the site is gone.
    using Forgotten = std::function<void(bool ok)>;
    using Detailed = std::function<void(const std::optional<SiteRecordDetails> &details)>;

    virtual ~SiteRecords() = default;

    // In no particular order.
    virtual void list(const QUuid &profile, Listed listed) = 0;
    virtual void details(const QUuid &profile, const QString &site, Detailed detailed) = 0;
    // Wakaba sets this policy before admitting an unlocked context.
    virtual std::chrono::seconds memoryTime() const { return std::chrono::weeks(1); }
    // These close the pages of the sites.
    virtual void forget(const QUuid &profile, const QString &site, Forgotten forgotten) = 0;
    virtual void forgetAll(const QUuid &profile, Forgotten forgotten) = 0;
};

} // namespace wakaba
