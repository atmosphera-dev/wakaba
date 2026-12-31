// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QObject>

#include <functional>
#include <optional>

namespace wakaba {

// Goes back by several pages at once, in the engine's own list of them. The page can't get in
// the way, as it could with its own "history.go()".
class HistoryWalk : public QObject
{
    Q_OBJECT

public:
    using Send = std::function<void(const QByteArray &json)>;

    explicit HistoryWalk(Send send) : m_send(std::move(send)) { }

    void back(int steps);
    // Something else is wanted, or nothing can be sent any more.
    void cancel();

    // True when the message was meant for this.
    bool receive(const QByteArray &json);

private:
    void go();
    void send(const QByteArray &method, const QByteArray &params);

    Send m_send;
    int m_lastId = 0;
    // While it waits for the list. Otherwise 0.
    int m_steps = 0;
    // The page to go to, once it is known.
    std::optional<int> m_entry;
};

} // namespace wakaba
