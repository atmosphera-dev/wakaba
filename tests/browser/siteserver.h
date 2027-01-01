// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHostAddress>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

// Several sites on the loopback interface. The engine finds every name under "localhost" there
// by itself.
class SiteServer : public QTcpServer
{
public:
    SiteServer()
    {
        if (!listen(QHostAddress::LocalHost))
            qFatal("The site server can't listen");
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = nextPendingConnection()) {
                ++connections;
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answer(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    // The page "/page" has the name of its site as the title.
    QUrl address(const QString &site, const QString &path = QStringLiteral("/page")) const
    {
        return QUrl(QStringLiteral("http://%1:%2%3").arg(site).arg(serverPort()).arg(path));
    }
    // One that leads elsewhere.
    QUrl redirect(const QString &site, const QUrl &destination) const
    {
        return address(site, QStringLiteral("/to?") + destination.toString(QUrl::FullyEncoded));
    }

    // Also those over which nothing was asked for.
    int connections = 0;
    // What was asked for, as "site/path".
    QStringList asked;
    QStringList askedAt(const QString &site) const
    {
        QStringList found = asked;
        found.removeIf([&](const QString &one) { return !one.startsWith(site + u'/'); });
        return found;
    }

private:
    void answer(QTcpSocket *socket)
    {
        if (socket->peek(1) == "\x16") {
            socket->abort();
            return;
        }
        if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
            return;
        const QList<QByteArray> lines = socket->readAll().split('\n');
        const QByteArray target = lines.front().split(' ').value(1);
        QByteArray site;
        for (const QByteArray &line : lines) {
            if (line.toLower().startsWith("host:"))
                site = line.mid(5).trimmed().split(':').value(0);
        }
        asked << QString::fromUtf8(site + target);

        QByteArray status = "200 OK";
        QByteArray headers = "Connection: close\r\nCache-Control: no-store\r\n";
        QByteArray body;
        if (target.startsWith("/to?")) {
            status = "302 Found";
            headers += "Location: " + target.mid(4) + "\r\n";
        } else if (target == "/file") {
            headers += "Content-Disposition: attachment; filename=lava.bin\r\n";
            body = "data";
        } else if (target.startsWith("/script?")) {
            headers += "Content-Type: text/javascript\r\nAccess-Control-Allow-Origin: *\r\n";
            body = QByteArray::fromPercentEncoding(target.mid(8));
        } else if (target.startsWith("/reporting?")) {
            headers += "Content-Type: text/html\r\nContent-Security-Policy: img-src 'none'; "
                       "report-uri "
                    + target.mid(11) + "\r\n";
            body = "<!doctype html><title>reporting</title><img src=/x.png>";
        } else if (target.startsWith("/hinting?")) {
            headers += "Content-Type: text/html\r\nLink: <" + target.mid(9)
                    + ">; rel=preload; as=image\r\n";
            body = "<!doctype html><title>hinting</title>";
        } else if (target == "/worker.js") {
            headers += "Content-Type: text/javascript\r\n";
            body = "onactivate = event => event.waitUntil(clients.claim());"
                   "onfetch = event => event.respondWith(new Response("
                   "'<!doctype html><title>stored</title>', {headers: {'Content-Type': "
                   "'text/html'}}));";
        } else if (target.startsWith("/page")) {
            headers += "Content-Type: text/html\r\nSet-Cookie: seen=1; Max-Age=9999\r\n";
            body = "<!doctype html><title>" + site + "</title><p>This is " + site;
        } else {
            status = "404 Not Found";
        }
        socket->write("HTTP/1.1 " + status + "\r\n" + headers
                      + "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        socket->disconnectFromHost();
    }
};
