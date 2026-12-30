// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QSortFilterProxyModel>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// The name in an opening tag with its brackets, for example "<h1>" for "<h1 id=". Empty for
// anything else.
QString tagIn(const QString &text);

// Of the rows of a source only those where an element begins, for where there is room for
// little more than its name. They have the roles of the source, and tag.
class TagRows : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT

public:
    enum Role { TagRole = Qt::UserRole + 1000 };

    using QSortFilterProxyModel::QSortFilterProxyModel;

    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Where a row of the source is here, or -1.
    Q_INVOKABLE int fromSource(int row) const;

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;

private:
    QString tagOf(int sourceRow) const;
};

} // namespace wakaba
