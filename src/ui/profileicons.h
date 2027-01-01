// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QColor>
#include <QSet>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// A light window surround and a dark fill for white lettering.
QVariantMap pictureColors(const QImage &picture);

// In the order of the picture book. Only the id is saved with a profile.
class ProfileIcons : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    enum Role { Id = Qt::UserRole + 1, Label, Category, Base, Deep };

    explicit ProfileIcons(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    QString nextIcon(const QSet<QString> &used) const;

    Q_INVOKABLE QUrl picture(const QString &id, int pixels) const;
    // Any picture as an address that holds it all, for a page. Empty when it can't be read.
    Q_INVOKABLE QUrl embedded(const QUrl &picture, int pixels) const;
    Q_INVOKABLE QColor base(const QString &id) const;
    Q_INVOKABLE QColor deep(const QString &id) const;
    Q_INVOKABLE QStringList colorIds() const;
    Q_INVOKABLE QVariantMap chrome(const QString &fallback, const QUrl &picture,
                                   const QString &colorId = {}) const;

private:
    struct Icon
    {
        QString id, label, category;
        QColor base, deep;
        QUrl small, medium, large;
    };
    const Icon &find(const QString &id) const;
    QList<Icon> m_icons;
    QList<Icon> m_places;
};

} // namespace wakaba
