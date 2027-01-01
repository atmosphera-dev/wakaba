// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Where the kid can open a site that the lists of this profile don't let open. The window fills it
// in, because the view doesn't know the other places; see PageView::placesAsked().
class OtherPlaces : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Only valid while a page view asks")
    // The handle of the profile itself.
    Q_PROPERTY(QString profile MEMBER profile)

public:
    struct Place
    {
        // In the words of whoever fills it in.
        int kind = 0;
        QString name = {};
        // The picture itself, as a "data:" address.
        QUrl picture = {};
        bool locked = false;
    };

    Q_INVOKABLE void add(int kind, const QString &name, const QUrl &picture, bool locked)
    {
        list.append({.kind = kind, .name = name, .picture = picture, .locked = locked});
    }

    QString profile;
    QList<Place> list;
};

} // namespace wakaba
