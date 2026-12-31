// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "place.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QUrl>

#include <optional>

namespace wakaba {

class ComputerSettings;
class ProfileRegistry;

// What another program may know about a place: only what the bar shows without a password.
// Nothing may be added here that says what is locked, open or used.
struct ListedPlace
{
    QString id;
    // "none", "guest" or "profile".
    QString kind;
    QString name;

    bool operator==(const ListedPlace &) const = default;
};
using ListedPlaces = QList<ListedPlace>;

// The places of the bar, in its order, for other programs. It needs no engine and no window.
class PlaceList : public QObject
{
    Q_OBJECT

public:
    // Both must outlive this object.
    PlaceList(const ProfileRegistry &registry, const ComputerSettings &computer,
              QObject *parent = nullptr);

    ListedPlaces places() const;
    bool has(const QString &id) const { return placeIn(m_registry, id).has_value(); }
    // A PNG as wide and as high as this, or smaller where the picture is. Nothing for a place
    // that doesn't exist.
    std::optional<QByteArray> picture(const QString &id, int size) const;

signals:
    // A name, a picture, or which places there are.
    void changed();

private:
    QUrl pictureOf(const Place &place, int size) const;
    void look();

    struct Shown
    {
        ListedPlaces places;
        QList<QUrl> pictures;

        bool operator==(const Shown &) const = default;
    };
    Shown shown() const;

    const ProfileRegistry &m_registry;
    const ComputerSettings &m_computer;
    // To tell whether something of it is different.
    Shown m_shown;
};

} // namespace wakaba
