// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "onlyprogram.h"
#include "placelist.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QObject>
#include <QVariantMap>

#include <functional>
#include <optional>

namespace wakaba {

// Offers the places of the bar on the session bus, so that a program that chooses where a link
// opens can show each of them. docs/dbus.md describes it for others.
class BusService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "app.atmosphera.Wakaba1")

public:
    // What became of it. Nothing when it could not be done at all.
    using Answered = std::function<void(std::optional<Answer>)>;
    using Opener = std::function<void(const StartRequest &, const Answered &)>;

    enum class Role {
        // The Wakaba that has the windows. It takes the name from the other kind, and waits for
        // it while a Wakaba on another screen has it.
        Browser,
        // Only answers while there is none, and gives way at once.
        StandIn,
    };

    // The places must outlive this object. Without a bus nothing happens.
    BusService(const PlaceList &places, Opener opener, Role role,
               const QDBusConnection &bus = QDBusConnection::sessionBus(),
               QObject *parent = nullptr);
    ~BusService() override;

    // Whether others reach this one now.
    bool hasName() const { return m_hasName; }
    // Whoever calls from now on reaches another one. Those who have called already are answered
    // before this returns.
    void leave();

public slots:
    Q_SCRIPTABLE wakaba::ListedPlaces ListPlaces();
    Q_SCRIPTABLE QByteArray Picture(const QString &id, int size);
    Q_SCRIPTABLE void Open(const QString &id, const QString &address, const QVariantMap &options);

signals:
    Q_SCRIPTABLE void PlacesChanged();
    // Somebody has asked for something.
    void asked();
    // Another one has the name now.
    void replaced();

private:
    void askForName(Role role);

    const PlaceList &m_places;
    const Opener m_opener;
    QDBusConnection m_bus;
    bool m_hasName = false;
};

} // namespace wakaba
