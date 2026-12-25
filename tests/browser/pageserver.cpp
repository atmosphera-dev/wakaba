// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pageserver.h"

#include <QFile>
#include <QTcpSocket>

using namespace Qt::StringLiterals;

PageServer::PageServer()
{
    if (!listen(QHostAddress::LocalHost))
        qFatal("The page server can't listen");
    connect(this, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *socket = nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answer(socket); });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}

QUrl PageServer::address(const QString &page) const
{
    return QUrl(QStringLiteral("http://127.0.0.1:%1/%2").arg(serverPort()).arg(page));
}

QStringList PageServer::said() const
{
    return m_said;
}

QStringList PageServer::requests() const
{
    return m_requests;
}

void PageServer::clear()
{
    m_said.clear();
    m_requests.clear();
}

void PageServer::answer(QTcpSocket *socket)
{
    // Requests of these pages are small and have no body.
    if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
        return;
    const QList<QByteArray> lines = socket->readAll().split('\n');
    const QUrl target = QUrl::fromEncoded(lines.front().split(' ').value(1));

    QByteArray cookies;
    for (const QByteArray &line : lines) {
        if (line.toLower().startsWith("cookie:"))
            cookies = line.mid(7).trimmed();
    }

    QByteArray headers = "Connection: close\r\nCache-Control: max-age=3600\r\n";
    QByteArray body;
    QByteArray status = "200 OK";
    if (target.path() == u"/say") {
        m_said << QUrl::fromPercentEncoding(target.query(QUrl::FullyEncoded).toLatin1());
    } else {
        m_requests << target.path() + u' ' + QString::fromLatin1(cookies);
        QFile file(u":/pages"_s + target.path());
        if (target.path() == u"/download") {
            headers += "Content-Disposition: attachment; filename=download.bin\r\n";
            body = "data";
        } else if (file.open(QIODevice::ReadOnly)) {
            headers += "Content-Type: text/html\r\nSet-Cookie: fromserver=1; Path=/\r\n";
            body = file.readAll();
        } else {
            status = "404 Not Found";
        }
    }
    socket->write("HTTP/1.1 " + status + "\r\n" + headers
                  + "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
    socket->disconnectFromHost();
}
