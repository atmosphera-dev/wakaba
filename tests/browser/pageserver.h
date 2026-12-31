// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QStringList>
#include <QTcpServer>
#include <QUrl>

// Serves the test pages on the loopback interface. Pages report back by asking
// for /say?text.
class PageServer : public QTcpServer
{
    Q_OBJECT

public:
    PageServer();

    QUrl address(const QString &page) const;

    // What pages said since the last clear(). Two things said shortly after each
    // other can arrive in any order.
    QStringList said() const;
    // The paths asked for and the cookies sent along, joined by a space.
    QStringList requests() const;
    // Where the browser said it came from, with each of them. Empty when it didn't.
    QStringList referrers() const;
    void clear();

private:
    void answer(QTcpSocket *socket);

    QStringList m_said;
    QStringList m_requests;
    QStringList m_referrers;
};
