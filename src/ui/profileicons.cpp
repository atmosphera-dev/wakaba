// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profileicons.h"
#include "roundedpicture.h"

#include <QBuffer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace Qt::StringLiterals;

namespace wakaba {

QVariantMap pictureColors(const QImage &picture)
{
    if (picture.isNull())
        return {};
    // Smooth scaling averages the picture in premultiplied color, so transparent
    // corners don't darken it. Keep the hue even for a very pale picture.
    const QColor mean =
            picture.scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).pixelColor(0, 0);
    if (!mean.alpha())
        return {};
    const auto tint = [](int c) { return 222 + qRound(c * 33.0 / 255); };
    const QColor base(tint(mean.red()), tint(mean.green()), tint(mean.blue()));
    // No channel brighter than #767676 (white contrast 4.54:1).
    const int peak = qMax(118, mean.value());
    const auto shade = [peak](int c) { return qRound(c * 118.0 / peak); };
    const QColor deep(shade(mean.red()), shade(mean.green()), shade(mean.blue()));
    return {{u"base"_s, base}, {u"deep"_s, deep}};
}

QVariantMap ProfileIcons::chrome(const QString &fallback, const QUrl &picture) const
{
    if (!picture.isEmpty()) {
        for (const auto &icon : m_icons) {
            if (picture == icon.small || picture == icon.medium || picture == icon.large)
                return {{u"base"_s, icon.base}, {u"deep"_s, icon.deep}};
        }
        const auto colors = pictureColors(loadPicture(picture, {32, 32}));
        if (!colors.isEmpty())
            return colors;
    }
    const auto &icon = find(fallback);
    return {{u"base"_s, icon.base}, {u"deep"_s, icon.deep}};
}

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

QString ProfileIcons::nextIcon(const QSet<QString> &used) const
{
    const auto book = u"open-book"_s;
    if (used.contains(book)) {
        for (const auto &icon : m_icons) {
            if (!used.contains(icon.id))
                return icon.id;
        }
    }
    return book;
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

QUrl ProfileIcons::embedded(const QUrl &picture, int pixels) const
{
    QByteArray png;
    QBuffer buffer(&png);
    return loadPicture(picture, {pixels, pixels}).save(&buffer, "PNG") ? pictureAddress(png)
                                                                       : QUrl();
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
