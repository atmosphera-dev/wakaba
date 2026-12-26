// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "testfiles.h"

#include <QHostAddress>
#include <QList>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

#include <utility>

inline QByteArray fileContent()
{
    QByteArray bytes(5000, '\0');
    for (int i = 0; i < bytes.size(); ++i)
        bytes[i] = char(i * 7);
    return bytes;
}

// Sends files in the way a test wants, and can stop in the middle.
class FileServer : public QTcpServer
{
public:
    FileServer()
    {
        if (!listen(QHostAddress::LocalHost))
            qFatal("The file server can't listen");
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answer(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    QUrl address(const QString &path) const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(serverPort()).arg(path));
    }

    // The header that names the file.
    QByteArray disposition;
    int ticks = 0;
    int filesAskedFor = 0;

    // Whether nobody gets a file anymore.
    bool offline = false;

    // Both apply to what stopped in the middle.
    void sendRest()
    {
        for (const auto &socket : std::exchange(m_stopped, {})) {
            if (socket) {
                socket->write(fileContent().sliced(2500));
                socket->disconnectFromHost();
            }
        }
    }
    void loseConnection()
    {
        for (const auto &socket : std::exchange(m_stopped, {})) {
            if (socket)
                socket->abort();
        }
    }
    int stopped() const { return int(m_stopped.size()); }

    bool isHolding() const { return m_held != nullptr; }
    void letGo()
    {
        if (m_held)
            send(m_held, "text/plain", "now");
    }

private:
    static void send(QTcpSocket *socket, const QByteArray &type, const QByteArray &body,
                     const QByteArray &headers = {})
    {
        start(socket, type,
              "Content-Length: " + QByteArray::number(body.size()) + "\r\n" + headers);
        socket->write(body);
        socket->disconnectFromHost();
    }

    static void start(QTcpSocket *socket, const QByteArray &type, const QByteArray &headers)
    {
        socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nCache-Control: no-store\r\n"
                      "Content-Type: "
                      + type + "\r\n" + headers + "\r\n");
    }

    void answer(QTcpSocket *socket)
    {
        if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
            return;
        const QByteArray request = socket->readAll();
        const QString path = QUrl::fromEncoded(request.split(' ').value(1)).path();
        const QByteArray size = "Content-Length: 5000\r\n";
        const QByteArray binary = "application/octet-stream";
        if (path == u"/page") {
            send(socket, "text/html", readFile(QStringLiteral(":/pages/downloads.html")));
        } else if (path == u"/tick") {
            ++ticks;
            send(socket, "text/plain", {});
        } else if (path == u"/hold") {
            m_held = socket;
        } else if (path == u"/favicon.ico") {
            send(socket, "text/plain", {});
        } else if (path == u"/cookie") {
            const bool known = request.contains("kid=1");
            send(socket, "text/plain", known ? "known" : "unknown",
                 "Content-Disposition: attachment; filename=volcano.bin\r\n");
        } else {
            ++filesAskedFor;
            if (offline) {
                socket->abort();
            } else if (path == u"/file") {
                send(socket, binary, fileContent());
            } else if (path == u"/attached") {
                // Text could be shown, but isn't meant to be.
                send(socket, "text/plain", fileContent(),
                     "Content-Disposition: " + disposition + "\r\n");
            } else if (path == u"/volcano.zip") {
                send(socket, "application/zip", fileContent());
            } else if (path == u"/unsized") {
                start(socket, binary, {});
                socket->write(fileContent());
                socket->disconnectFromHost();
            } else if (path == u"/large") {
                send(socket, binary, QByteArray(4'000'000, 'x'));
            } else if (path == u"/slow") {
                start(socket, binary, size);
                socket->write(fileContent().first(2500));
                m_stopped << socket;
            } else {
                socket->abort();
            }
        }
    }

    QList<QPointer<QTcpSocket>> m_stopped;
    QPointer<QTcpSocket> m_held;
};
