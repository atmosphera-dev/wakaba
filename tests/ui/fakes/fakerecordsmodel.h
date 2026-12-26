// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QList>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Site records with the roles of the real model; see SiteRecord.qml.
class FakeRecordsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

public:
    enum Role {
        SiteRole = Qt::UserRole + 1,
        LastVisitRole,
        ForgetDateRole,
        VisitedPagesRole,
        CookieCountRole,
        StoredSizeRole,
    };

    // Starts with the sites of the approved look.
    explicit FakeRecordsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void forget(const QString &site);
    Q_INVOKABLE void forgetAll();
    // A site of which nothing but its name is known.
    Q_INVOKABLE void addUnknown(const QString &site);
    // Adds sites with these many visited pages each.
    Q_INVOKABLE void addMany(int sites, int pages);

private:
    struct Record
    {
        QString site;
        QDateTime lastVisit;
        QVariant visitedPages;
        QVariant cookieCount;
        QVariant storedSize;
    };

    void add(const Record &record);

    QList<Record> m_records;
};

} // namespace wakaba
