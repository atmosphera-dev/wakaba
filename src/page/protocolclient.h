// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <optional>

namespace wakaba {

class ProtocolTransport;

struct ProtocolReply
{
    enum class Outcome {
        Answered,
        // The page said no; error has its reason.
        Refused,
        // The page went away before it answered.
        PageGone,
    };

    Outcome outcome = Outcome::Answered;
    QJsonObject result = {};
    QString error = {};

    bool ok() const { return outcome == Outcome::Answered; }
};

// Requests and events of the DevTools protocol.
//
// Every request ends in exactly one reply, unless the one who asked is gone first.
// Messages hold what the page shows, so they are never logged.
class ProtocolClient : public QObject
{
    Q_OBJECT

public:
    using Callback = std::function<void(const ProtocolReply &)>;

    enum class Lifetime {
        // The answer is worthless once the page changes.
        Page,
        // The request is about the connection and stays valid on the next page.
        Connection,
    };

    // The transport must outlive the client.
    explicit ProtocolClient(ProtocolTransport *transport, QObject *parent = nullptr);
    ~ProtocolClient() override;

    void send(const QString &method, const QJsonObject &params = {});
    // The callback is not called once context is destroyed.
    void request(const QString &method, const QJsonObject &params, const QObject *context,
                 Callback callback, Lifetime lifetime = Lifetime::Page);

    // For a page change: open requests end as PageGone, their late replies are dropped.
    void dropPageRequests();

signals:
    void eventReceived(const QString &method, const QJsonObject &params);

private:
    struct Pending
    {
        QPointer<const QObject> context;
        Callback callback;
        Lifetime lifetime = Lifetime::Page;
    };

    int write(const QString &method, const QJsonObject &params, std::optional<Pending> pending);
    void receive(const QByteArray &json);

    ProtocolTransport *m_transport;
    QHash<int, Pending> m_pending;
    int m_lastId = 0;
};

} // namespace wakaba
