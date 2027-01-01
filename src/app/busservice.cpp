// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "busservice.h"

#include "platform.h"
#include "startaddress.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>

#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

const QString busName = u"app.atmosphera.Wakaba"_s;
const QString busPath = u"/app/atmosphera/Wakaba"_s;
const QString errorName = u"app.atmosphera.Wakaba1.Error."_s;
// The bus answers at once. In milliseconds, for one that doesn't while Wakaba is ending.
constexpr int patience = 1000;

QDBusMessage callToBus(const QString &method, const QVariantList &arguments = {})
{
    QDBusMessage call =
            QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s,
                                           u"org.freedesktop.DBus"_s, method);
    call.setArguments(arguments);
    return call;
}

} // namespace

QDBusArgument &operator<<(QDBusArgument &argument, const ListedPlace &place)
{
    argument.beginStructure();
    argument << place.id << place.kind << place.name;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, ListedPlace &place)
{
    argument.beginStructure();
    argument >> place.id >> place.kind >> place.name;
    argument.endStructure();
    return argument;
}

BusService::BusService(const PlaceList &places, Opener opener, Role role,
                       const QDBusConnection &bus, QObject *parent)
    : QObject(parent), m_places(places), m_opener(std::move(opener)), m_bus(bus)
{
    if (!m_bus.isConnected())
        return;
    qDBusRegisterMetaType<ListedPlace>();
    qDBusRegisterMetaType<ListedPlaces>();
    const auto is = [](const QString &name) { return name == busName; };
    connect(m_bus.interface(), &QDBusConnectionInterface::serviceRegistered, this,
            [this, is](const QString &name) { m_hasName = m_hasName || is(name); });
    connect(m_bus.interface(), &QDBusConnectionInterface::serviceUnregistered, this,
            [this, is](const QString &name) {
                if (is(name) && std::exchange(m_hasName, false))
                    emit replaced();
            });
    connect(&m_places, &PlaceList::changed, this, &BusService::PlacesChanged);
    // Before the name: from then on others call.
    if (m_bus.registerObject(busPath, this, QDBusConnection::ExportScriptableContents))
        askForName(role);
}

BusService::~BusService()
{
    leave();
}

void BusService::askForName(Role role)
{
    // Qt can't ask for the name in this way. The numbers are those of the bus.
    constexpr quint32 allowReplacement = 1;
    constexpr quint32 replaceExisting = 2;
    constexpr quint32 doNotQueue = 4;
    constexpr quint32 isOwner = 1;
    const quint32 flags = role == Role::Browser ? replaceExisting : allowReplacement | doNotQueue;
    const QDBusMessage request = callToBus(u"RequestName"_s, {busName, flags});
    if (role == Role::Browser) {
        // The kid doesn't wait for the bus. It says when the name is there.
        m_bus.asyncCall(request);
        return;
    }
    const QDBusReply<quint32> answer = m_bus.call(request);
    m_hasName = answer.isValid() && answer.value() == isOwner;
}

void BusService::leave()
{
    if (!m_bus.isConnected() || !m_bus.objectRegisteredAt(busPath))
        return;
    m_hasName = false;
    m_bus.call(callToBus(u"ReleaseName"_s, {busName}), QDBus::Block, patience);
    // What was sent before that has arrived now.
    QCoreApplication::sendPostedEvents(this);
    m_bus.unregisterObject(busPath);
    // The answers are on their way when this one is there, also if the program ends at once.
    m_bus.call(callToBus(u"GetId"_s), QDBus::Block, patience);
}

ListedPlaces BusService::ListPlaces()
{
    emit asked();
    return m_places.places();
}

QByteArray BusService::Picture(const QString &id, int size)
{
    emit asked();
    if (size <= 0) {
        sendErrorReply(QDBusError::InvalidArgs, u"The size has to be more than 0."_s);
        return {};
    }
    const auto picture = m_places.picture(id, size);
    if (!picture)
        sendErrorReply(errorName + u"UnknownPlace"_s, u"There is no such place."_s);
    return picture.value_or(QByteArray());
}

void BusService::Open(const QString &id, const QString &address, const QVariantMap &options)
{
    emit asked();
    if (!m_places.has(id)) {
        sendErrorReply(errorName + u"UnknownPlace"_s, u"There is no such place."_s);
        return;
    }
    if (address.toUtf8().size() > StartRequest::longestText) {
        sendErrorReply(QDBusError::InvalidArgs, u"The address is too long."_s);
        return;
    }
    const QByteArray activation = options.value(u"activation-token"_s).toString().toUtf8();
    if (activation.size() > StartRequest::longestActivation) {
        sendErrorReply(QDBusError::InvalidArgs, u"The activation token is too long."_s);
        return;
    }
    StartRequest request = requestFor(address);
    request.place = id;
    request.newWindow = options.value(u"new-window"_s).toBool();
    request.activation = activation;
    request.started = platform::presentMoment();
    if (!calledFromDBus()) {
        m_opener(request, [](std::optional<Answer>) { });
        return;
    }
    setDelayedReply(true);
    m_opener(request, [bus = m_bus, call = message()](std::optional<Answer> answer) {
        if (answer == Answer::Done)
            bus.send(call.createReply());
        else if (answer == Answer::UnknownPlace)
            bus.send(call.createErrorReply(errorName + u"UnknownPlace"_s,
                                           u"There is no such place."_s));
        else
            bus.send(call.createErrorReply(errorName + u"CannotStart"_s,
                                           u"Wakaba can't be started."_s));
    });
}

} // namespace wakaba
