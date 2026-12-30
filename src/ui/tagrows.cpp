// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tagrows.h"

#include <QVariantList>
#include <QVariantMap>

#include <algorithm>

namespace wakaba {

using namespace Qt::StringLiterals;

QString tagIn(const QString &text)
{
    if (!text.startsWith(u'<') || text.startsWith("</"_L1) || text.startsWith("<!"_L1))
        return {};
    const auto end = std::find_if(text.cbegin() + 1, text.cend(), [](QChar letter) {
        return letter.isSpace() || letter == u'>' || letter == u'/';
    });
    return end - text.cbegin() > 1 ? text.first(end - text.cbegin()) + u'>' : QString();
}

QString TagRows::tagOf(int sourceRow) const
{
    if (!sourceModel())
        return {};
    const int role = sourceModel()->roleNames().key("spans", -1);
    const QVariantList spans = sourceModel()->index(sourceRow, 0).data(role).toList();
    const QVariantMap first = spans.isEmpty() ? QVariantMap() : spans.first().toMap();
    return first.value(u"kind"_s) == u"tag"_s ? tagIn(first.value(u"text"_s).toString())
                                              : QString();
}

bool TagRows::filterAcceptsRow(int row, const QModelIndex &) const
{
    return !tagOf(row).isEmpty();
}

QVariant TagRows::data(const QModelIndex &index, int role) const
{
    return role == TagRole ? tagOf(mapToSource(index).row())
                           : QSortFilterProxyModel::data(index, role);
}

QHash<int, QByteArray> TagRows::roleNames() const
{
    QHash<int, QByteArray> names = QSortFilterProxyModel::roleNames();
    names.insert(TagRole, "tag");
    return names;
}

int TagRows::fromSource(int row) const
{
    return sourceModel() ? mapFromSource(sourceModel()->index(row, 0)).row() : -1;
}

} // namespace wakaba
