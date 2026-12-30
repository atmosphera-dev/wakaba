// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profileicons.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace Qt::StringLiterals;

namespace wakaba {

ProfileIcons::ProfileIcons(QObject *parent) : QAbstractListModel(parent)
{
    QFile file(u":/profile-icons/manifest.json"_s);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << file.errorString();
        return;
    }
    const auto icons = QJsonDocument::fromJson(file.readAll()).object()["icons"_L1].toArray();
    for (const auto &entry : icons) {
        const auto icon = entry.toObject();
        const auto files = icon["files"_L1].toObject();
        const auto url = [&files](QLatin1StringView key) {
            return QUrl(u"qrc:/profile-icons/"_s + files[key].toString());
        };
        m_icons.append({icon["id"_L1].toString(), icon["label"_L1].toString(),
                        icon["category"_L1].toString(), QColor(icon["chrome_base"_L1].toString()),
                        QColor(icon["chrome_deep"_L1].toString()), url("png_64"_L1),
                        url("png_128"_L1), url("png_256"_L1)});
    }
}

int ProfileIcons::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_icons.size();
}

QHash<int, QByteArray> ProfileIcons::roleNames() const
{
    return {{Id, "iconId"},
            {Label, "label"},
            {Category, "category"},
            {Base, "chromeBase"},
            {Deep, "chromeDeep"}};
}

QVariant ProfileIcons::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_icons.size())
        return {};
    const auto &icon = m_icons.at(index.row());
    switch (role) {
    case Id:
        return icon.id;
    case Label:
    case Qt::DisplayRole:
        return icon.label;
    case Category:
        return icon.category;
    case Base:
        return icon.base;
    case Deep:
        return icon.deep;
    default:
        return {};
    }
}

const ProfileIcons::Icon &ProfileIcons::find(const QString &id) const
{
    for (const auto &icon : m_icons)
        if (icon.id == id)
            return icon;
    static const Icon missing;
    return missing;
}

QUrl ProfileIcons::picture(const QString &id, int pixels) const
{
    const auto &icon = find(id);
    return pixels <= 64 ? icon.small : pixels <= 128 ? icon.medium : icon.large;
}

QColor ProfileIcons::base(const QString &id) const
{
    return find(id).base;
}

QColor ProfileIcons::deep(const QString &id) const
{
    return find(id).deep;
}

} // namespace wakaba
