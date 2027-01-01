// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "siterecordsmodel.h"

#include <QPointer>

#include <algorithm>
#include <utility>

namespace wakaba {

namespace {

bool newestFirst(const SiteRecord &a, const SiteRecord &b)
{
    if (a.lastVisit != b.lastVisit)
        return a.lastVisit > b.lastVisit;
    return a.site < b.site;
}

} // namespace

SiteRecordsModel::SiteRecordsModel(SiteRecords &records, const QUuid &profile, QObject *parent)
    : QAbstractListModel(parent), m_backend(records), m_profile(profile)
{
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &SiteRecordsModel::refresh);
}

int SiteRecordsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_records.size());
}

QVariant SiteRecordsModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const SiteRecord &record = m_records.at(index.row());
    switch (role) {
    case Site:
        return record.site;
    case LastVisit:
        return record.lastVisit ? *record.lastVisit : QVariant();
    case ForgetDate:
        return record.lastVisit ? record.lastVisit->addSecs(m_backend.memoryTime().count())
                                : QVariant();
    // v0.3.1 exposes no list of visited pages, not even its memory-only history.
    case VisitedPages:
        return {};
    case CookieCount: {
        const auto found = m_details.constFind(record.site);
        return found != m_details.cend() && found->storedCookies >= 0 && found->sessionCookies >= 0
                ? QVariant(found->storedCookies + found->sessionCookies)
                : QVariant();
    }
    case StoredSize: {
        const auto found = m_details.constFind(record.site);
        return found != m_details.cend() ? QVariant(found->storedSize) : QVariant();
    }
    }
    return {};
}

QHash<int, QByteArray> SiteRecordsModel::roleNames() const
{
    return {{Site, "site"},
            {LastVisit, "lastVisit"},
            {ForgetDate, "forgetDate"},
            {VisitedPages, "visitedPages"},
            {CookieCount, "cookieCount"},
            {StoredSize, "storedSize"}};
}

void SiteRecordsModel::setActive(bool active)
{
    if (m_retired || active == this->active())
        return;
    if (active) {
        m_timer.start();
        refresh();
    } else {
        m_timer.stop();
    }
    emit activeChanged();
}

int SiteRecordsModel::rowOf(const QString &site) const
{
    for (int row = 0; row < m_records.size(); ++row) {
        if (m_records.at(row).site == site)
            return row;
    }
    return -1;
}

void SiteRecordsModel::removeAt(int row)
{
    const QString site = m_records.at(row).site;
    m_details.remove(site);
    beginRemoveRows({}, row, row);
    m_records.removeAt(row);
    endRemoveRows();
    if (m_chosen == site) {
        m_chosen.clear();
        invalidateDetails();
    }
}

void SiteRecordsModel::replace(const QList<SiteRecord> &records)
{
    QList<SiteRecord> ordered = records;
    std::sort(ordered.begin(), ordered.end(), newestFirst);
    // Preserve delegates/selection when only the time or details changed.
    for (int row = int(m_records.size()) - 1; row >= 0; --row) {
        const QString site = m_records.at(row).site;
        if (std::none_of(records.begin(), records.end(),
                         [&](const SiteRecord &record) { return record.site == site; }))
            removeAt(row);
    }
    for (int row = 0; row < ordered.size(); ++row) {
        const SiteRecord &record = ordered.at(row);
        const int oldRow = rowOf(record.site);
        if (oldRow < 0) {
            beginInsertRows({}, row, row);
            m_records.insert(row, record);
            endInsertRows();
        } else {
            if (oldRow != row) {
                beginMoveRows({}, oldRow, oldRow, {}, row);
                m_records.move(oldRow, row);
                endMoveRows();
            }
            if (m_records.at(row) == record)
                continue;
            m_records[row] = record;
            emit dataChanged(index(row), index(row));
        }
    }
}

void SiteRecordsModel::refresh()
{
    if (m_retired || m_reading || m_progress == 1 || (m_held && m_loaded))
        return;
    m_reading = true;
    const int request = ++m_listRequest;
    m_backend.list(m_profile, [self = QPointer(this), request](const auto &records) {
        if (!self || self->m_retired || self->m_listRequest != request)
            return;
        self->m_reading = false;
        // The next one comes when they are let go.
        if (self->m_held && self->m_loaded)
            return;
        if (records) {
            self->m_loaded = true;
            self->m_problem.clear();
            self->replace(*records);
            self->readDetails();
        } else {
            self->m_problem = tr("Wakaba could not read the site records. Try again.");
        }
        emit self->changed();
    });
}

void SiteRecordsModel::choose(const QString &site)
{
    if (m_retired || m_chosen == site)
        return;
    m_chosen = site;
    invalidateDetails();
    readDetails();
    emit changed();
}

void SiteRecordsModel::readDetails()
{
    if (m_retired || m_readingDetails || m_chosen.isEmpty() || rowOf(m_chosen) < 0
        || m_progress == 1)
        return;
    m_readingDetails = true;
    const int request = ++m_detailRequest;
    const QString site = m_chosen;
    m_backend.details(m_profile, site, [self = QPointer(this), request, site](const auto &details) {
        if (!self || self->m_retired || self->m_detailRequest != request)
            return;
        self->m_readingDetails = false;
        const int row = self->rowOf(site);
        if (row < 0)
            return;
        if (details)
            self->m_details.insert(site, *details);
        else
            self->m_details.remove(site);
        emit self->dataChanged(self->index(row), self->index(row), {CookieCount, StoredSize});
    });
}

void SiteRecordsModel::invalidateDetails()
{
    ++m_detailRequest;
    m_readingDetails = false;
}

QStringList SiteRecordsModel::forgettingSites() const
{
    QStringList sites = m_gone;
    if (!m_forgettingSite.isEmpty())
        sites << m_forgettingSite;
    return sites + m_waiting;
}

void SiteRecordsModel::setHeld(bool held)
{
    if (m_retired || m_held == held)
        return;
    m_held = held;
    if (!held) {
        for (const QString &site : std::exchange(m_gone, {})) {
            if (const int row = rowOf(site); row >= 0)
                removeAt(row);
        }
        emit changed();
        refresh();
    }
    emit heldChanged();
}

void SiteRecordsModel::forget(const QString &site)
{
    if (m_retired || forgettingAll() || site.isEmpty() || rowOf(site) < 0
        || forgettingSites().contains(site))
        return;
    if (m_progress == 1) {
        m_waiting << site;
        emit changed();
    } else {
        startForget(site, false);
    }
}

void SiteRecordsModel::forgetAll()
{
    if (m_retired || forgettingAll())
        return;
    if (m_progress == 1) {
        m_waitingAll = true;
        m_waiting.clear();
        emit changed();
    } else {
        startForget({}, true);
    }
}

void SiteRecordsModel::forgetNext()
{
    if (std::exchange(m_waitingAll, false)) {
        startForget({}, true);
        return;
    }
    while (!m_waiting.isEmpty()) {
        const QString site = m_waiting.takeFirst();
        if (rowOf(site) >= 0) {
            startForget(site, false);
            return;
        }
    }
}

void SiteRecordsModel::startForget(const QString &site, bool all)
{
    if (m_retired || m_progress == 1)
        return;
    m_forgettingSite = site;
    m_forgettingAll = all;
    m_progress = 1;
    ++m_listRequest;
    m_reading = false;
    invalidateDetails();
    emit changed();
    const auto answer = [self = QPointer(this)](bool ok) {
        if (self && !self->m_retired)
            self->finishForget(ok);
    };
    if (all)
        m_backend.forgetAll(m_profile, answer);
    else
        m_backend.forget(m_profile, site, answer);
}

void SiteRecordsModel::finishForget(bool ok)
{
    const QString site = std::exchange(m_forgettingSite, {});
    const bool all = std::exchange(m_forgettingAll, false);
    if (ok && m_held && !all) {
        m_gone << site;
    } else if (ok) {
        for (int row = int(m_records.size()) - 1; row >= 0; --row) {
            if (all || m_records.at(row).site == site)
                removeAt(row);
        }
    }
    if (ok && all)
        m_gone.clear();
    m_progress = ok ? 0 : 2;
    // Otherwise it is said where the kid was asked.
    if (!ok && !all && m_chosen != site)
        m_problem = tr("Wakaba could not forget everything. Try again.");
    emit changed();
    forgetNext();
    refresh();
}

void SiteRecordsModel::retire()
{
    m_retired = true;
    m_timer.stop();
    invalidateDetails();
    ++m_listRequest;
    beginResetModel();
    m_records.clear();
    m_details.clear();
    m_chosen.clear();
    m_problem.clear();
    m_forgettingSite.clear();
    m_forgettingAll = false;
    m_waiting.clear();
    m_waitingAll = false;
    m_gone.clear();
    m_held = false;
    m_progress = 0;
    endResetModel();
    emit changed();
    emit activeChanged();
}

} // namespace wakaba
