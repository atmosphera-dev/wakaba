// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakerecordsmodel.h"

#include <QVariantMap>

using namespace Qt::StringLiterals;

namespace wakaba {

namespace {

QVariant page(const QString &title, const QString &address)
{
    return QVariantMap{{u"title"_s, title}, {u"address"_s, address}};
}

QDateTime december(int day, int hour, int minute)
{
    return QDateTime(QDate(2026, 12, day), QTime(hour, minute));
}

} // namespace

FakeRecordsModel::FakeRecordsModel(QObject *parent)
    : QAbstractListModel(parent),
      m_records{
              {u"fieldbook.example"_s, december(24, 16, 12),
               QVariantList{page(u"Volcanoes"_s, u"https://fieldbook.example/earth/volcanoes"_s)},
               1, 48'000},
              {u"wikipedia.org"_s, december(23, 10, 30),
               QVariantList{page(u"Volcano"_s, u"https://en.wikipedia.org/wiki/Volcano"_s),
                            page(u"Lava"_s, u"https://ru.wikipedia.org/wiki/Lava"_s)},
               3, 1'240'000},
              {u"skyclub.example"_s, december(21, 19, 45),
               QVariantList{page({}, u"https://skyclub.example/night-sky"_s)}, 0, 9'000},
              {u"atlas.example"_s, december(19, 9, 20),
               QVariantList{page(u"World atlas"_s, u"https://atlas.example/"_s)}, 12, 310'000},
      }
{
}

int FakeRecordsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_records.size());
}

QVariant FakeRecordsModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Record &record = m_records.at(index.row());
    switch (role) {
    case SiteRole:
        return record.site;
    case LastVisitRole:
        return record.lastVisit.isValid() ? record.lastVisit : QVariant();
    case ForgetDateRole:
        return record.lastVisit.isValid() ? record.lastVisit.addDays(7) : QVariant();
    case VisitedPagesRole:
        return record.visitedPages;
    case CookieCountRole:
        return record.cookieCount;
    case StoredSizeRole:
        return record.storedSize;
    }
    return {};
}

QHash<int, QByteArray> FakeRecordsModel::roleNames() const
{
    return {
            {SiteRole, "site"},
            {LastVisitRole, "lastVisit"},
            {ForgetDateRole, "forgetDate"},
            {VisitedPagesRole, "visitedPages"},
            {CookieCountRole, "cookieCount"},
            {StoredSizeRole, "storedSize"},
    };
}

void FakeRecordsModel::forget(const QString &site)
{
    for (int row = 0; row < m_records.size(); ++row) {
        if (m_records.at(row).site != site)
            continue;
        beginRemoveRows({}, row, row);
        m_records.removeAt(row);
        endRemoveRows();
        return;
    }
}

void FakeRecordsModel::forgetAll()
{
    beginResetModel();
    m_records.clear();
    endResetModel();
}

void FakeRecordsModel::addUnknown(const QString &site)
{
    add({site, {}, {}, {}, {}});
}

void FakeRecordsModel::addMany(int sites, int pages)
{
    for (int number = 1; number <= sites; ++number) {
        const QString site = u"site-%1.example"_s.arg(number);
        QVariantList visited;
        for (int i = 1; i <= pages; ++i)
            visited << page(u"Page %1"_s.arg(i), u"https://%1/%2"_s.arg(site).arg(i));
        add({site, december(18, 12, 0), visited, 1, 1'000});
    }
}

void FakeRecordsModel::add(const Record &record)
{
    const int row = int(m_records.size());
    beginInsertRows({}, row, row);
    m_records << record;
    endInsertRows();
}

} // namespace wakaba
