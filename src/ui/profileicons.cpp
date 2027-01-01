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

namespace {
struct WindowColor
{
    QString id;
    QColor base, deep;
};

const WindowColor palette[] = {
    {u"sky"_s, QColor(0xdceffc), QColor(0x075985)},
    {u"mint"_s, QColor(0xd9f2e8), QColor(0x11634f)},
    {u"lime"_s, QColor(0xe9f3cf), QColor(0x456510)},
    {u"honey"_s, QColor(0xfff0c7), QColor(0x855000)},
    {u"coral"_s, QColor(0xffe1d8), QColor(0xa33623)},
    {u"rose"_s, QColor(0xfbe0ec), QColor(0x962953)},
    {u"violet"_s, QColor(0xece3ff), QColor(0x6237a2)},
    {u"slate"_s, QColor(0xe1e8f0), QColor(0x384f68)},
};
} // namespace

QStringList ProfileIcons::colorIds() const
{
    QStringList ids;
    for (const auto &color : palette)
        ids.append(color.id);
    return ids;
}

QVariantMap ProfileIcons::chrome(const QString &fallback, const QUrl &picture,
                                const QString &colorId) const
{
    for (const auto &color : palette) {
        if (color.id == colorId)
            return {{u"base"_s, color.base}, {u"deep"_s, color.deep}};
    }
    if (!picture.isEmpty()) {
        for (const auto &place : m_places) {
            if (picture == place.small)
                return {{u"base"_s, place.base}, {u"deep"_s, place.deep}};
        }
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
    // Defaults only: never offered as a profile icon or drawn by nextIcon().
    const QUrl none(u"qrc:/places/no-profile.svg"_s);
    const QUrl guest(u"qrc:/places/guest.svg"_s);
    m_places = {{u"no-profile"_s, {}, {}, QColor(0xe1e8f0), QColor(0x344e68), none, none, none},
                {u"guest"_s, {}, {}, QColor(0xffe7d6), QColor(0x963915), guest, guest, guest}};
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
    for (const auto &place : m_places)
        if (place.id == id)
            return place;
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
