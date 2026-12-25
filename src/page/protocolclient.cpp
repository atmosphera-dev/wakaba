// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "protocolclient.h"

#include "protocoltransport.h"

#include <QJsonDocument>

#include <algorithm>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

ProtocolClient::ProtocolClient(ProtocolTransport *transport, QObject *parent)
    : QObject(parent), m_transport(transport)
{
    m_transport->setReceiver([this](const QByteArray &json) { receive(json); });
}

ProtocolClient::~ProtocolClient()
{
    m_transport->setReceiver({});
}

void ProtocolClient::send(const QString &method, const QJsonObject &params)
{
    write(method, params, std::nullopt);
}

void ProtocolClient::request(const QString &method, const QJsonObject &params,
                             const QObject *context, Callback callback, Lifetime lifetime)
{
    write(method, params, Pending{context, std::move(callback), lifetime});
}

void ProtocolClient::dropPageRequests()
{
    QList<int> ids;
    for (auto it = m_pending.cbegin(); it != m_pending.cend(); ++it) {
        if (it->lifetime == Lifetime::Page)
            ids.append(it.key());
    }
    std::ranges::sort(ids);

    QList<Pending> dropped;
    for (const int id : std::as_const(ids))
        dropped.append(m_pending.take(id));
    // Only now, because a callback may already ask the next question.
    for (const Pending &pending : std::as_const(dropped)) {
        if (pending.context)
            pending.callback({.outcome = ProtocolReply::Outcome::PageGone});
    }
}

int ProtocolClient::write(const QString &method, const QJsonObject &params,
                          std::optional<Pending> pending)
{
    const int id = ++m_lastId;
    // Before sending, because the answer can arrive from inside send().
    if (pending)
        m_pending.insert(id, *std::move(pending));

    QJsonObject message{{u"id"_s, id}, {u"method"_s, method}};
    if (!params.isEmpty())
        message.insert(u"params"_s, params);
    m_transport->send(QJsonDocument(message).toJson(QJsonDocument::Compact));
    return id;
}

void ProtocolClient::receive(const QByteArray &json)
{
    const QJsonObject message = QJsonDocument::fromJson(json).object();
    // Messages of other targets, such as frames from other sites.
    if (message.contains("sessionId"_L1))
        return;

    const QString method = message.value("method"_L1).toString();
    if (!method.isEmpty()) {
        emit eventReceived(method, message.value("params"_L1).toObject());
        return;
    }

    const auto it = m_pending.constFind(message.value("id"_L1).toInt());
    if (it == m_pending.cend())
        return;
    const Pending pending = *it;
    m_pending.erase(it);
    if (!pending.context)
        return;

    if (message.contains("error"_L1)) {
        pending.callback({.outcome = ProtocolReply::Outcome::Refused,
                          .error = message.value("error"_L1)["message"_L1].toString()});
    } else {
        pending.callback({.result = message.value("result"_L1).toObject()});
    }
}

} // namespace wakaba
