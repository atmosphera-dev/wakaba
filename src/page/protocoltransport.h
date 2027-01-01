// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>

#include <functional>
#include <utility>

namespace wakaba {

// Carries DevTools protocol messages to one page and back.
//
// Everything happens on one thread. The receiver may be called from inside send().
class ProtocolTransport
{
public:
    using Receiver = std::function<void(const QByteArray &json)>;

    ProtocolTransport() = default;
    virtual ~ProtocolTransport() = default;
    ProtocolTransport(const ProtocolTransport &) = delete;
    ProtocolTransport &operator=(const ProtocolTransport &) = delete;

    virtual void send(const QByteArray &json) = 0;

    // Called for each received message. Replaces the receiver set before.
    void setReceiver(Receiver receiver) { m_receiver = std::move(receiver); }

protected:
    // For implementations: hands a message from the page to the receiver.
    void receive(const QByteArray &json) const
    {
        if (m_receiver)
            m_receiver(json);
    }

private:
    Receiver m_receiver;
};

} // namespace wakaba
